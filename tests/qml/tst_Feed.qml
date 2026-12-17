import QtQuick
import QtTest

import Logos.Theme

// Directory import, not `import Basecamp.Shell` — see tst_IntentInstallDialog.
import "../../src/Basecamp/Shell"
import "../../src/Basecamp/Shell/Feed.js" as Feed

// Activity, on home and in the panel (docs/experiments/NOTIFICATIONS.md,
// OBJECTS.md "Feed"): the pinned Important tier over the feed, who a row came from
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
        compare(marked, ["a"], "only objects are marked; notifications are seen on top of Activity")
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
        compare(findChild(feed, "feed.row.0.source").text, "Station Finder")
        // An app that calls itself Basecamp still reads as itself.
        compare(findChild(feed, "feed.row.1.source").text, "Basecamp (fake_host)")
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

    function test_pills_are_one_row_that_scrolls() {
        const types = ["account", "asset", "transaction", "message", "post", "community", "contact", "news", "x.chat.conversation"]
        const rows = []
        types.forEach((t, i) => { for (let k = 0; k <= i; ++k) rows.push(row("o:" + t + k, "object", "objects_demo", t, rows.length + 1)) })
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { rows: rows, apps: apps, filterable: true, width: 320 })
        const bar = findChild(feed, "feed.pills")
        tryVerify(() => bar.count === feed.allPills.length, 1000, "every pill in the row, no More")
        verify(bar.height <= 44, "one row")
        verify(bar.contentWidth > bar.width, "wider than the panel: it scrolls")
        compare(findChild(feed, "feed.pill.all").text.indexOf("All"), 0, "All comes first")
        // More to the right: that edge fades, the left doesn't.
        verify(findChild(feed, "feed.pills.fadeRight").visible)
        verify(!findChild(feed, "feed.pills.fadeLeft").visible)
        // Dragged to the end: the right edge is plain, the left fades.
        bar.contentX = bar.contentWidth - bar.width
        tryVerify(() => bar.atXEnd)
        verify(!findChild(feed, "feed.pills.fadeRight").visible)
        verify(findChild(feed, "feed.pills.fadeLeft").visible)
        // An app's own type reads capitalised.
        compare(feed.pillText("x.chat.conversation"), "Conversation")
        // Wide: all fit, nothing fades.
        feed.width = 2000
        tryVerify(() => bar.atXBeginning && bar.atXEnd)
        verify(!findChild(feed, "feed.pills.fadeRight").visible)
    }

    // ── Important: pinned notifications, above the feed ──

    function pinnedItem(id, extra) {
        return Object.assign({ id: id, app: "notify_demo", title: id, body: "", level: "info", icon: "",
                               time: Date.now(), important: true, action: "", read: false, open: false,
                               pinned: true }, extra || {})
    }

    function test_pinned_are_the_important_rows_with_their_action() {
        const items = [
            pinnedItem("n4", { title: "Reward to claim", body: "2 vouchers", icon: "file:///s.png", time: 40,
                               action: "Claim", read: true, open: true }),
            pinnedItem("n3", { title: "Back online", time: 30 }),
            { id: "n2", app: "notify_demo", title: "Epoch 3", body: "", level: "info", icon: "", time: 20,
              important: false, action: "", read: true, open: false, pinned: false },
            pinnedItem("n1", { app: "", time: 10 }),
            null ]
        const rows = Feed.pinned(items)
        compare(rows.length, 2, "activity is the feed's; one with no app is nobody's")
        compare(rows[0], { id: "n:n4", source: "notification", ref: "n4", app: "notify_demo", type: "notification",
                           title: "Reward to claim", subtitle: "2 vouchers", icon: "file:///s.png",
                           iconFullBleed: false, time: 40, unseen: false, level: "info", action: "Claim" })
        verify(rows[1].unseen, "not seen yet: its dot")
        compare(Feed.pinned(undefined), [])
    }

    SignalSpy { id: doneSpy; signalName: "done" }
    SignalSpy { id: allDoneSpy; signalName: "allDone" }

    function test_two_tiers_and_dismiss_is_done_not_removed() {
        const top = Feed.pinned([
            pinnedItem("n2", { title: "Reward to claim", action: "Claim" }),
            pinnedItem("n1", { title: "Sync failed", level: "error", time: Date.now() - 5000 })])
        const rows = [row("o:1", "object", "objects_demo", "transaction", Date.now() - 1000),
                      row("n:0", "notification", "notify_demo", "notification", Date.now() - 9000)]
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { important: top, rows: rows, apps: apps, filterable: true })
        doneSpy.target = feed; doneSpy.clear()
        allDoneSpy.target = feed; allDoneSpy.clear()
        dismissedSpy.target = feed; dismissedSpy.clear()
        activatedSpy.target = feed; activatedSpy.clear()
        tryVerify(() => findChild(feed, "feed.important.1") !== null)
        verify(findChild(feed, "feed.important").visible)
        tryVerify(() => findChild(feed, "feed.important.label").mapToItem(feed, 0, 0).y >= 0, 1000,
                  "what is pinned is on screen, not scrolled above the list")
        compare(findChild(feed, "feed.important.label").text, "Important · 2")
        verify(findChild(feed, "feed.feedLabel").visible)
        // The feed under it holds only its own rows (the pills count them, not the pinned).
        compare(findChild(feed, "feed.list").count, 2)
        tryVerify(() => findChild(feed, "feed.pill.all") !== null)
        compare(findChild(feed, "feed.pill.all").text, "All  2")
        // Each pinned row: new, its app's name, its action, ✕ that is done; no
        // tint (it looks like a feed row; the heading and the dot set it apart).
        const first = findChild(feed, "feed.important.0")
        verify(first.isNew)
        verify(Qt.colorEqual(first.color, findChild(feed, "feed.important.1").color))
        compare(findChild(feed, "feed.important.0.source").text, "Station Finder")
        const action = findChild(feed, "feed.important.0.action")
        verify(action.visible)
        compare(action.text, "Claim")
        verify(!findChild(feed, "feed.important.1.action").visible, "no action, no button")
        action.clicked()
        compare(activatedSpy.count, 1, "the action opens the app")
        compare(activatedSpy.signalArguments[0][0].ref, "n2")
        const x = findChild(feed, "feed.important.0.dismiss")
        compare(x.Accessible.name, "Dismiss")
        x.clicked()
        compare(doneSpy.count, 1)
        compare(doneSpy.signalArguments[0][0].ref, "n2")
        compare(dismissedSpy.count, 0, "dismissing a pinned one never removes it")
        findChild(feed, "feed.important.all").activated("")
        compare(allDoneSpy.count, 1)
        findChild(feed, "feed.important.1").forceActiveFocus()
        keyClick(Qt.Key_Return)
        compare(activatedSpy.count, 2)
        compare(activatedSpy.signalArguments[1][0].ref, "n1")
        // Done: the host moves them down; the top says nothing.
        feed.important = []
        verify(!findChild(feed, "feed.important").visible)
        // The feed keeps its heading: Earlier, and Clear.
        verify(findChild(feed, "feed.feedLabel").visible)
    }

    function test_empty_states_say_what_comes() {
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem, { apps: apps })
        tryVerify(() => findChild(feed, "feed.empty") !== null)
        // Nothing at all: one line, no tier labels.
        verify(findChild(feed, "feed.empty").visible)
        verify(findChild(feed, "feed.empty").text.indexOf("stays on top until you have seen it") >= 0)
        verify(!findChild(feed, "feed.important").visible)
        verify(!findChild(feed, "feed.feedLabel").visible)
        // Something important, nothing else yet.
        feed.important = Feed.pinned([pinnedItem("n1", { title: "Hi" })])
        verify(findChild(feed, "feed.important").visible)
        verify(findChild(feed, "feed.empty").text.indexOf("Nothing else yet") === 0)
        // The tier grew on top of the list: it is on screen, not scrolled above it,
        // also when it grows again.
        tryVerify(() => findChild(feed, "feed.important.label").mapToItem(feed, 0, 0).y >= 0, 1000)
        feed.important = feed.important.concat(Feed.pinned([pinnedItem("n2"), pinnedItem("n3")]))
        tryVerify(() => findChild(feed, "feed.important.label").mapToItem(feed, 0, 0).y >= 0, 1000)
        // Nothing pinned: the tier hides.
        const card = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { apps: apps, rows: [row("o:1", "object", "objects_demo", "transaction", 1)] })
        tryVerify(() => findChild(card, "feed.important") !== null)
        verify(!findChild(card, "feed.important").visible)
        // Earlier with Clear, which asks the host to clear the feed.
        verify(findChild(card, "feed.feedLabel").visible)
        let cleared = 0
        card.clearRequested.connect(() => ++cleared)
        findChild(card, "feed.clear").activated("")
        compare(cleared, 1)
        compare(findChild(card, "feed.important.all").text, "Clear")
    }

    // ── The panel's settings button (the phone page's header) ────────────
    // Context ActivityPanel reads: `backend`, `activityLog`, `shellPrefs`.
    property QtObject backend: QtObject {
        property var notifications: null
        property int objectsRevision: 0
        property var launcherApps: []
        function homeFeed(max) { return { rows: [], total: 0 } }
        function markObjectsSeen(refs) {}
        function clearFeed() {}
    }
    property QtObject activityLog: QtObject {
        property var entries: []
        function clear() {}
    }
    property QtObject shellPrefs: QtObject { property bool toastsMuted: false }
    Component {
        id: panelComp
        ActivityPanel { width: 390; height: 640 }
    }
    SignalSpy { id: settingsSpy; signalName: "notificationSettingsRequested" }
    property real savedViewWidth: 0
    function initTestCase() { savedViewWidth = Theme.viewWidth }
    function cleanup() { Theme.viewWidth = savedViewWidth }

    function test_the_phone_panel_has_notification_settings_just_before_close() {
        Theme.viewWidth = 390   // touch sizes, as the page above the one bar
        const panel = createTemporaryObject(panelComp, testCase.Window.window.contentItem, { compact: true })
        settingsSpy.target = panel; settingsSpy.clear()
        waitForRendering(panel)
        const settings = findChild(panel, "activityPanel.feed.settings")
        const close = findChild(panel, "activityPanel.feed.close")
        verify(settings && settings.visible, "a settings button")
        verify(close.visible)
        compare(settings.parent, close.parent, "in the header's row")
        // Just before ✕: nothing shown between them.
        verify(settings.x + settings.width <= close.x)
        for (const sibling of close.parent.children)
            if (sibling !== settings && sibling !== close && sibling.visible)
                verify(sibling.x + sibling.width <= settings.x, "nothing between: " + sibling.objectName)
        // A 44 px hit area at touch density.
        verify(settings.width >= Theme.size.touchTarget, "width " + settings.width)
        verify(settings.height >= Theme.size.touchTarget, "height " + settings.height)
        compare(settings.Accessible.name, "Notification settings")
        mouseClick(settings)
        compare(settingsSpy.count, 1)
    }

    function test_the_desktop_panel_has_no_settings_button() {
        const panel = createTemporaryObject(panelComp, testCase.Window.window.contentItem, { compact: false })
        waitForRendering(panel)
        verify(!findChild(panel, "activityPanel.feed.settings").visible)
        verify(findChild(panel, "activityPanel.feed.close").visible)
    }
}
