import QtQuick
import QtTest

// Directory import, not `import Basecamp.Shell` — see tst_IntentInstallDialog.
import "../../src/Basecamp/Shell"

// The bell's list and the toasts: what apps posted. Data in, signals out; the
// host's NotificationCenter is faked by a plain object with the same surface.
TestCase {
    id: testCase
    name: "Notifications"
    when: windowShown
    width: 420
    height: 640

    readonly property var two: [
        { id: "n2", app: "radio_ui", title: "New station", body: "<b>Parallel</b> Society", level: "info",
          icon: "", time: Date.now(), read: false },
        { id: "n1", app: "chat_ui", title: "Sync failed", body: "", level: "error",
          icon: "", time: Date.now() - 120000, read: true }
    ]
    readonly property var apps: [{ name: "radio_ui", displayName: "Radio" }, { name: "chat_ui", displayName: "Chat" }]

    Component {
        id: feedComp
        NotificationsFeed { objectName: "feed"; width: 400; height: 600 }
    }
    SignalSpy { id: activatedSpy; signalName: "activated" }
    SignalSpy { id: dismissedSpy; signalName: "dismissed" }
    SignalSpy { id: clearSpy; signalName: "clearRequested" }

    function test_empty_list_says_where_they_come_from() {
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem)
        verify(findChild(feed, "feed.empty").visible)
        verify(!findChild(feed, "feed.clear").visible)
    }

    function test_rows_name_the_sender_from_basecamp_and_text_stays_plain() {
        const feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { items: two, apps: apps })
        tryVerify(() => findChild(feed, "feed.item.1") !== null)
        const row = findChild(feed, "feed.item.0")
        compare(row.Accessible.name, "Radio: New station")
        activatedSpy.target = feed
        dismissedSpy.target = feed
        clearSpy.target = feed
        mouseClick(row, row.width / 3, row.height / 2)
        compare(activatedSpy.count, 1)
        compare(activatedSpy.signalArguments[0][0], "n2")
        findChild(feed, "feed.item.1.dismiss").clicked()
        compare(dismissedSpy.count, 1)
        compare(dismissedSpy.signalArguments[0][0], "n1")
        findChild(feed, "feed.clear").activated("")
        compare(clearSpy.count, 1, "the list asks; the host clears")
    }

    // ── Toasts ──

    QtObject {
        id: fakeCenter
        property var items: []
        signal posted(var n)
        property string activatedId: ""
        function activate(id) { activatedId = id }
    }
    Component {
        id: toastsComp
        NotificationToasts { center: fakeCenter; apps: testCase.apps }
    }

    function post(n) {
        fakeCenter.items = [n].concat(fakeCenter.items)
        fakeCenter.posted(n)
    }
    function note(id, app, level, tag) {
        return { id: id, app: app, title: "T " + id, body: "", level: level, tag: tag || "", icon: "" }
    }

    function init() { fakeCenter.items = []; fakeCenter.activatedId = "" }

    function test_toasts_show_newest_first_three_at_most() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem)
        verify(t.height >= 1, "never zero tall")
        for (const i of [1, 2, 3, 4]) post(note("n" + i, "radio_ui", "warning"))
        compare(t.count, 3)
        tryVerify(() => findChild(t, "notificationToast.0") !== null)
        compare(findChild(t, "notificationToast.0").notification.id, "n4")
        tryVerify(() => t.height > 1, 1000, "grows with its toasts (the Column lays out on polish)")
    }

    function test_current_apps_calm_toasts_are_not_shown_but_warnings_are() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem, { currentApp: "radio_ui" })
        post(note("n1", "radio_ui", "info"))
        compare(t.count, 0)
        post(note("n2", "radio_ui", "warning"))
        compare(t.count, 1)
    }

    function test_same_tag_replaces_and_a_dismissed_one_goes() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem)
        post(note("n1", "radio_ui", "warning", "stations"))
        post(note("n2", "radio_ui", "warning", "stations"))
        compare(t.count, 1)
        fakeCenter.items = []
        fakeCenter.itemsChanged()
        compare(t.count, 0)
    }

    function test_phone_keeps_one_and_a_calm_one_waits_behind_a_warning() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem,
                                        { compact: true, availableWidth: 390 })
        verify(t.width <= 390)
        post(note("n1", "chat_ui", "error"))
        post(note("n2", "radio_ui", "info"))
        compare(t.count, 1)
        compare(findChild(t, "notificationToast.0").notification.id, "n1")
    }

    function test_open_list_shows_no_toasts_and_a_click_opens_the_sender() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem)
        post(note("n1", "radio_ui", "warning"))
        const card = findChild(t, "notificationToast.0")
        mouseClick(card, card.width / 3, card.height / 2)
        compare(fakeCenter.activatedId, "n1")
        t.listOpen = true
        compare(t.count, 0)
        post(note("n2", "radio_ui", "warning"))
        compare(t.count, 0)
    }
}
