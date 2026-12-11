import QtQuick
import QtTest

// Directory import, not `import Basecamp.Shell` — see tst_IntentInstallDialog.
import "../../src/Basecamp/Shell"
import "../../src/Basecamp/Shell/Feed.js" as Feed

// Home's feed and the Activity panel (docs/experiments/OBJECTS.md "Feed"):
// who a row came from (never what an app says it is), new on this visit,
// Basecamp's events merged in and marked, the pills and search, paging and
// the cap. The host side (ordering, the 200 cap, retract, rate caps) is
// tests/home_feed_test.cpp.
TestCase {
    id: testCase
    name: "Feed"
    when: windowShown
    width: 420
    height: 640

    readonly property var apps: [
        { name: "objects_demo", displayName: "Pocket Wallet", iconPath: "file:///w.png" },
        { name: "notify_demo", displayName: "Station Finder", iconPath: "" },
        { name: "fake_host", displayName: "Basecamp", iconPath: "" },
        { name: "copy_wallet", displayName: "pocket wallet ", iconPath: "" }
    ]
    function row(id, source, app, type, time, extra) {
        return Object.assign({ id: id, source: source, ref: id.slice(2), app: app, type: type,
                               title: "T " + id, subtitle: "", icon: "", iconFullBleed: false,
                               time: time, unseen: false, level: "", progress: -1 }, extra || {})
    }

    function test_a_row_names_its_app_from_basecamps_list_only() {
        compare(Feed.sourceOf("notify_demo", apps).label, "Station Finder")
        // Calling itself Basecamp, or another installed app's name: the module name follows.
        compare(Feed.sourceOf("fake_host", apps).label, "Basecamp (fake_host)")
        compare(Feed.sourceOf("copy_wallet", apps).label, "pocket wallet (copy_wallet)")
        compare(Feed.sourceOf("objects_demo", apps).label, "Pocket Wallet (objects_demo)")
        // Not installed (a core module): its module name, no icon.
        compare(Feed.sourceOf("wallet_module", apps), { label: "wallet_module", icon: "", fullBleed: false })
        compare(Feed.sourceOf("notify_demo", [{ name: "notify_demo", displayName: "Settings" }]).label,
                "Settings (notify_demo)")
    }

    function test_new_on_this_visit_marks_objects_seen_once() {
        const rows = [row("o:a", "object", "objects_demo", "transaction", 3, { unseen: true }),
                      row("n:b", "notification", "notify_demo", "notification", 2, { unseen: true }),
                      row("o:c", "object", "objects_demo", "account", 1)]
        let marked = []
        let map = Feed.visit({}, rows, refs => marked = marked.concat(refs))
        compare(marked, ["a"], "only objects are marked; notifications are the bell's")
        verify(map["o:a"] && map["n:b"] && !map["o:c"])
        // Seen now: the next step keeps the dots and marks nothing.
        const after = rows.map(r => Object.assign({}, r, { unseen: r.source === "notification" }))
        const again = Feed.visit(map, after, refs => marked = marked.concat(refs))
        compare(again, map)
        compare(marked, ["a"])
    }

    function test_basecamp_events_merge_newest_first_and_stay_basecamps() {
        const host = Feed.hostRows([{ kind: "installed", time: 5, app: "objects_demo", title: "Pocket Wallet was installed", detail: "" },
                                    { kind: "error", time: 1, app: "", title: "Offline", detail: "x" }])
        compare(host.length, 2)
        compare(host[0].source, "basecamp")
        compare(host[1].level, "error")
        const all = Feed.merge([row("o:a", "object", "objects_demo", "transaction", 6),
                                row("o:b", "object", "objects_demo", "transaction", 5)], host)
        compare(all.map(r => r.source), ["object", "object", "basecamp", "basecamp"])
        compare(all[1].id, "o:b", "an app's row first at the same time")
        // Pills: Basecamp first, then types by count.
        compare(Feed.pills(all), [{ id: "basecamp", count: 2 }, { id: "transaction", count: 2 }])
        compare(Feed.filter(all, "basecamp", "").length, 2)
        compare(Feed.filter(all, "transaction", "").length, 2)
        // Search: word starts in the title, the subtitle or the app's name.
        compare(Feed.filter(all, "", "pock wal", r => Feed.sourceOf(r.app, apps).label).length, 3)
        compare(Feed.filter(all, "", "offl").length, 1)
        compare(Feed.filter(all, "", "ffline").length, 0)
    }

    Component {
        id: feedComp
        AppFeed { objectName: "feed"; width: 400; height: 600 }
    }
    SignalSpy { id: activatedSpy; signalName: "activated" }
    SignalSpy { id: dismissedSpy; signalName: "dismissed" }

    function test_rows_show_their_app_and_only_notifications_dismiss() {
        const rows = [row("n:1", "notification", "notify_demo", "notification", Date.now()),
                      row("o:2", "object", "fake_host", "transaction", Date.now() - 1000,
                          { title: "Basecamp: update installed", unseen: true, progress: 40 }),
                      row("b:0", "basecamp", "objects_demo", "basecamp", Date.now() - 2000)]
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { rows: rows, apps: apps, newIds: { "o:2": true } })
        activatedSpy.target = feed; activatedSpy.clear()
        dismissedSpy.target = feed; dismissedSpy.clear()
        tryVerify(() => findChild(feed, "feed.row.2") !== null)
        verify(!findChild(feed, "feed.empty").visible)
        compare(findChild(feed, "feed.row.0.source").text, "Station Finder · Notification")
        // An app that calls itself Basecamp still reads as itself.
        compare(findChild(feed, "feed.row.1.source").text, "Basecamp (fake_host) · Transaction")
        verify(!findChild(feed, "feed.row.1.basecampMark").visible)
        verify(findChild(feed, "feed.row.1.new").visible)
        verify(findChild(feed, "feed.row.1.progress").visible)
        compare(findChild(feed, "feed.row.1.title").textFormat, Text.PlainText)
        // Basecamp's own row: its mark and name, not the app's.
        verify(findChild(feed, "feed.row.2.basecampMark").visible)
        compare(findChild(feed, "feed.row.2.source").text, "Basecamp")
        // ✕ only on a notification.
        verify(findChild(feed, "feed.row.0.dismiss").visible)
        verify(!findChild(feed, "feed.row.1.dismiss").visible)
        findChild(feed, "feed.row.0.dismiss").clicked()
        compare(dismissedSpy.count, 1)
        compare(dismissedSpy.signalArguments[0][0].ref, "1")
        mouseClick(findChild(feed, "feed.row.1"))
        compare(activatedSpy.count, 1)
        compare(activatedSpy.signalArguments[0][0].app, "fake_host")
        mouseClick(findChild(feed, "feed.row.2"))
        compare(activatedSpy.count, 1, "Basecamp's rows open nothing")
        // Keys: Enter opens, Delete dismisses a notification; Basecamp's rows are no stop.
        verify(!findChild(feed, "feed.row.2").activeFocusOnTab)
        findChild(feed, "feed.row.1").forceActiveFocus()
        keyClick(Qt.Key_Return)
        compare(activatedSpy.count, 2)
        keyClick(Qt.Key_Delete)
        compare(dismissedSpy.count, 1, "an object is not dismissed from the feed")
        findChild(feed, "feed.row.0").forceActiveFocus()
        keyClick(Qt.Key_Delete)
        compare(dismissedSpy.count, 2)
    }

    function test_show_more_pages_and_the_cap_is_said() {
        const rows = []
        for (let i = 0; i < 45; ++i) rows.push(row("o:" + i, "object", "objects_demo", "transaction", 1000 - i))
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { rows: rows, total: 260, apps: apps })
        const list = findChild(feed, "feed.list")
        compare(list.count, 30)
        list.positionViewAtEnd()
        let more = null
        tryVerify(() => (more = findChild(feed, "feed.more")) !== null && more.visible)
        compare(more.text, "Show more (15)")
        more.clicked()
        compare(list.count, 45)
        list.positionViewAtEnd()
        let capped = null
        tryVerify(() => (capped = findChild(feed, "feed.capped")) !== null && capped.visible)
        verify(capped.text.indexOf("45 of 260") >= 0)
    }

    function test_filterable_has_search_and_pills() {
        const rows = [row("o:1", "object", "objects_demo", "transaction", 3),
                      row("n:2", "notification", "notify_demo", "notification", 2),
                      row("b:0", "basecamp", "", "basecamp", 1)]
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { rows: rows, apps: apps, filterable: true })
        verify(findChild(feed, "feed.search").visible)
        verify(findChild(feed, "feed.pills").visible)
        const list = findChild(feed, "feed.list")
        compare(list.count, 3)
        tryVerify(() => findChild(feed, "feed.pill.basecamp") !== null)
        findChild(feed, "feed.pill.basecamp").clicked()
        compare(list.count, 1)
        findChild(feed, "feed.pill.all").clicked()
        feed.query = "station"
        compare(list.count, 1)
        feed.query = "nothing here"
        compare(list.count, 0)
        verify(findChild(feed, "feed.empty").visible)
        compare(findChild(feed, "feed.empty").text, "Nothing matches.")
    }
}
