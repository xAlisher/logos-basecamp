import QtQuick
import QtTest

// Directory import, not `import Basecamp.Shell` — see tst_IntentInstallDialog.
import "../../src/Basecamp/Shell"

// Toasts: only for Activity's "needs you" tier (what apps posted, unread),
// never for what apps publish. Data in, signals out; the host's
// NotificationCenter is faked by a plain object with the same surface. The
// two tiers themselves are tests/qml/tst_Feed.qml.
TestCase {
    id: testCase
    name: "Notifications"
    when: windowShown
    width: 420
    height: 640

    readonly property var apps: [{ name: "radio_ui", displayName: "Radio" }, { name: "chat_ui", displayName: "Chat" }]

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
        return { id: id, app: app, title: "T " + id, body: "", level: level, tag: tag || "", icon: "", read: false }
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

    function test_open_panel_shows_no_toasts_and_a_click_opens_the_sender() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem)
        post(note("n1", "radio_ui", "warning"))
        const card = findChild(t, "notificationToast.0")
        mouseClick(card, card.width / 3, card.height / 2)
        compare(fakeCenter.activatedId, "n1")
        t.panelOpen = true
        compare(t.count, 0)
        post(note("n2", "radio_ui", "warning"))
        compare(t.count, 0)
    }

    function test_read_elsewhere_its_toast_goes() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem)
        post(note("n1", "radio_ui", "warning"))
        post(note("n2", "radio_ui", "warning"))
        compare(t.count, 2)
        // Read in Activity (or its tab looked at): it no longer needs you.
        fakeCenter.items = fakeCenter.items.map(n => Object.assign({}, n, { read: n.id === "n1" }))
        fakeCenter.itemsChanged()
        compare(t.count, 1)
        compare(findChild(t, "notificationToast.0").notification.id, "n2")
    }

    // What apps publish (basecamp.objects.publish) changes the feed, never
    // toasts: only the center's `posted` makes one.
    QtObject {
        id: fakeBackend
        property int objectsRevision: 0
        property var launcherApps: testCase.apps
    }
    function test_published_objects_never_toast() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem)
        for (let i = 0; i < 3; ++i) fakeBackend.objectsRevision++
        fakeCenter.itemsChanged()
        compare(t.count, 0)
        post(note("n1", "radio_ui", "warning"))
        compare(t.count, 1, "a posted notification does")
    }
}
