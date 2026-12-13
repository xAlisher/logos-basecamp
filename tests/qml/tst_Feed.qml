import QtQuick
import QtTest

// Directory import, not `import Basecamp.Shell` — see tst_IntentInstallDialog.
import "../../src/Basecamp/Shell"
import "../../src/Basecamp/Shell/Feed.js" as Feed

// Activity, on home and in the panel (docs/experiments/NOTIFICATIONS.md,
// OBJECTS.md "Feed"): the "needs you" tier over the feed, who a row came from
// (never what an app says it is), new on this visit, Basecamp's events merged
// in and marked, the pills and search, paging and the cap. The host side (ordering, the 200 cap, retract, rate caps) is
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
                               time: time, unseen: false, level: "" }, extra || {})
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
        compare(marked, ["a"], "only objects are marked; notifications are read in needs you")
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
                          { title: "Basecamp: update installed", subtitle: "Sending, 2 of 5 confirmations",
                            unseen: true, progress: 40 }),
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
        // No progress bar: the status text says it (an app's `progress` is not drawn).
        compare(findChild(feed, "feed.row.1.progress"), null)
        compare(findChild(feed, "feed.row.1.title").textFormat, Text.PlainText)
        // Basecamp's own row: its mark and name, not the app's.
        verify(findChild(feed, "feed.row.2.basecampMark").visible)
        compare(findChild(feed, "feed.row.2.source").text, "Basecamp")
        // ✕ only on a notification; in the feed it removes it.
        verify(findChild(feed, "feed.row.0.dismiss").visible)
        compare(findChild(feed, "feed.row.0.dismiss").Accessible.name, "Remove")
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

    function test_filterable_has_pills_and_no_search() {
        const rows = [row("o:1", "object", "objects_demo", "transaction", 3),
                      row("n:2", "notification", "notify_demo", "notification", 2),
                      row("b:0", "basecamp", "", "basecamp", 1)]
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { rows: rows, apps: apps, filterable: true })
        compare(findChild(feed, "feed.search"), null, "the panel has no search")
        verify(findChild(feed, "feed.pills").visible)
        const list = findChild(feed, "feed.list")
        compare(list.count, 3)
        tryVerify(() => findChild(feed, "feed.pill.basecamp") !== null)
        findChild(feed, "feed.pill.basecamp").clicked()
        compare(list.count, 1)
        // The list never hands its focus to a row (a ring nobody tabbed to).
        list.forceActiveFocus()
        compare(list.currentIndex, -1)
        verify(!list.itemAtIndex(0).activeFocus, "no row takes the focus unasked")
        compare(list.itemAtIndex(0).border.width, 0)
        list.itemAtIndex(0).forceActiveFocus()
        verify(list.itemAtIndex(0).border.width > 0, "a row given the focus shows it")
        findChild(feed, "feed.pill.all").clicked()
        compare(list.count, 3)
    }

    function test_pills_are_one_row_with_more() {
        const types = ["account", "asset", "transaction", "message", "post", "community", "contact", "news", "x.chat.conversation"]
        const rows = []
        types.forEach((t, i) => { for (let k = 0; k <= i; ++k) rows.push(row("o:" + t + k, "object", "objects_demo", t, rows.length + 1)) })
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { rows: rows, apps: apps, filterable: true, width: 320 })
        const bar = findChild(feed, "feed.pills")
        tryVerify(() => feed.pillsInRow.length > 0)
        verify(feed.pillsInRow.length < feed.allPills.length, "some go under More")
        const more = findChild(feed, "feed.pill.more")
        verify(more.visible)
        verify(bar.height <= 44, "one row")
        compare(feed.pillsInRow[0].id, "", "All comes first")
        // A pill picked under More takes a place in the row.
        const hidden = feed.allPills.find(p => !feed.pillsInRow.some(q => q.id === p.id))
        feed.pill = hidden.id
        tryVerify(() => feed.pillsInRow.some(q => q.id === hidden.id))
        verify(bar.height <= 44, "still one row")
        // An app's own type reads capitalised.
        compare(feed.pillText("x.chat.conversation"), "Conversation")
        // Wide: all fit, no More.
        feed.width = 2000
        tryVerify(() => feed.pillsInRow.length === feed.allPills.length)
        verify(!more.visible)
    }

    // ── Needs you: unread notifications, above the feed ──

    function test_needs_you_is_the_unread_notifications_as_rows() {
        const items = [
            { id: "n3", app: "notify_demo", title: "New station", body: "Parallel Society", level: "info",
              icon: "file:///s.png", time: 30, read: false },
            { id: "n2", app: "notify_demo", title: "Old one", body: "", level: "info", icon: "", time: 20, read: true },
            { id: "n1", app: "", title: "No app", body: "", level: "info", icon: "", time: 10, read: false },
            null ]
        const rows = Feed.needsYou(items)
        compare(rows.length, 1, "read ones are the feed's; one with no app is nobody's")
        compare(rows[0], { id: "n:n3", source: "notification", ref: "n3", app: "notify_demo", type: "notification",
                           title: "New station", subtitle: "Parallel Society", icon: "file:///s.png",
                           iconFullBleed: false, time: 30, unseen: true, level: "info" })
        compare(Feed.needsYou(undefined), [])
    }

    SignalSpy { id: readSpy; signalName: "markedRead" }
    SignalSpy { id: readAllSpy; signalName: "allMarkedRead" }

    function test_two_tiers_and_needs_you_reads_rather_than_removes() {
        const needs = Feed.needsYou([
            { id: "n2", app: "notify_demo", title: "New station", body: "", level: "info", icon: "", time: Date.now(), read: false },
            { id: "n1", app: "notify_demo", title: "Sync failed", body: "", level: "error", icon: "", time: Date.now() - 5000, read: false }])
        const rows = [row("o:1", "object", "objects_demo", "transaction", Date.now() - 1000),
                      row("n:0", "notification", "notify_demo", "notification", Date.now() - 9000)]
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { needsYou: needs, rows: rows, apps: apps, filterable: true,
                                             calmText: "Nothing needs you right now." })
        readSpy.target = feed; readSpy.clear()
        readAllSpy.target = feed; readAllSpy.clear()
        dismissedSpy.target = feed; dismissedSpy.clear()
        activatedSpy.target = feed; activatedSpy.clear()
        tryVerify(() => findChild(feed, "feed.needsYou.1") !== null)
        verify(findChild(feed, "feed.needsYou").visible)
        tryVerify(() => findChild(feed, "feed.needsYou.label").mapToItem(feed, 0, 0).y >= 0, 1000,
                  "what needs you is on screen, not scrolled above the list")
        compare(findChild(feed, "feed.needsYou.label").text, "Needs you · 2")
        verify(!findChild(feed, "feed.needsYou.calm").visible)
        verify(findChild(feed, "feed.feedLabel").visible)
        // The feed under it holds only its own rows (the pills count them, not what needs you).
        compare(findChild(feed, "feed.list").count, 2)
        tryVerify(() => findChild(feed, "feed.pill.all") !== null)
        compare(findChild(feed, "feed.pill.all").text, "All  2")
        // Each needs-you row: new, its app's name, ✕ that reads it.
        const top = findChild(feed, "feed.needsYou.0")
        verify(top.isNew)
        compare(findChild(feed, "feed.needsYou.0.source").text, "Station Finder · Notification")
        const x = findChild(feed, "feed.needsYou.0.dismiss")
        compare(x.Accessible.name, "Dismiss")
        x.clicked()
        compare(readSpy.count, 1)
        compare(readSpy.signalArguments[0][0].ref, "n2")
        compare(dismissedSpy.count, 0, "dismissing from needs you never removes it")
        findChild(feed, "feed.needsYou.all").activated("")
        compare(readAllSpy.count, 1)
        findChild(feed, "feed.needsYou.1").forceActiveFocus()
        keyClick(Qt.Key_Return)
        compare(activatedSpy.count, 1)
        compare(activatedSpy.signalArguments[0][0].ref, "n1")
        // Read: the host moves it down; the tier says nothing needs you.
        feed.needsYou = []
        verify(findChild(feed, "feed.needsYou.calm").visible)
        compare(findChild(feed, "feed.needsYou.label").text, "Needs you")
        verify(!findChild(feed, "feed.needsYou.all").visible)
    }

    function test_empty_states_say_what_comes() {
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { apps: apps, calmText: "Nothing needs you right now." })
        tryVerify(() => findChild(feed, "feed.empty") !== null)
        // Nothing at all: one line, no tier labels.
        verify(findChild(feed, "feed.empty").visible)
        verify(findChild(feed, "feed.empty").text.indexOf("When an app needs you") >= 0)
        verify(!findChild(feed, "feed.needsYou").visible)
        verify(!findChild(feed, "feed.feedLabel").visible)
        // Something needs you, nothing else yet.
        feed.needsYou = Feed.needsYou([{ id: "n1", app: "notify_demo", title: "Hi", body: "", level: "info",
                                         icon: "", time: Date.now(), read: false }])
        verify(findChild(feed, "feed.needsYou").visible)
        verify(findChild(feed, "feed.empty").text.indexOf("Nothing else yet") === 0)
        // The tier grew on top of the list: it is on screen, not scrolled above it,
        // also when it grows again.
        tryVerify(() => findChild(feed, "feed.needsYou.label").mapToItem(feed, 0, 0).y >= 0, 1000)
        feed.needsYou = feed.needsYou.concat(Feed.needsYou([{ id: "n2", app: "notify_demo", title: "Two", body: "",
                                                             level: "info", icon: "", time: Date.now(), read: false }]))
        feed.needsYou = feed.needsYou.concat(Feed.needsYou([{ id: "n3", app: "notify_demo", title: "Three", body: "",
                                                             level: "info", icon: "", time: Date.now(), read: false }]))
        tryVerify(() => findChild(feed, "feed.needsYou.label").mapToItem(feed, 0, 0).y >= 0, 1000)
        // Home's card (no calm text): with nothing needing you the tier hides.
        const card = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { apps: apps, rows: [row("o:1", "object", "objects_demo", "transaction", 1)] })
        tryVerify(() => findChild(card, "feed.needsYou") !== null)
        verify(!findChild(card, "feed.needsYou").visible)
        verify(!findChild(card, "feed.feedLabel").visible)
    }
}
