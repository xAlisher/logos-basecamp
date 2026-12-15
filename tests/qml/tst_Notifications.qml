import QtQuick
import QtTest

// Directory import, not `import Basecamp.Shell` — see tst_IntentInstallDialog.
import "../../src/Basecamp/Shell"

// Toasts: only for important notifications (what apps posted, pinned),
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
        property string actionId: ""
        function activateAction(id) { actionId = id }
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

    function init() { fakeCenter.items = []; fakeCenter.activatedId = ""; fakeCenter.actionId = "" }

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
        // Read in Activity (or its tab looked at): its toast goes.
        fakeCenter.items = fakeCenter.items.map(n => Object.assign({}, n, { read: n.id === "n1" }))
        fakeCenter.itemsChanged()
        compare(t.count, 1)
        compare(findChild(t, "notificationToast.0").notification.id, "n2")
    }

    // Basecamp's own notices go to the same stack, as Basecamp's (#612's
    // intent notices and a failed link; there is no second kind of toast).
    QtObject {
        id: fakeHost
        signal intentSwitched(string providerLabel, string intent, string requesterLabel)
        signal intentBlocked(string requesterLabel, string intent, string requester)
        signal linkFailed(string reason)
        property var shown: null
        function showIntentRule(intent, requester) { shown = { intent: intent, requester: requester } }
    }
    Component {
        id: hostedToastsComp
        NotificationToasts { center: fakeCenter; apps: testCase.apps; host: fakeHost }
    }

    function test_basecamps_notices_share_the_stack_and_its_action_works() {
        fakeHost.shown = null
        const t = createTemporaryObject(hostedToastsComp, testCase.Window.window.contentItem)
        post(note("n1", "radio_ui", "warning"))
        fakeHost.intentBlocked("Radio", "chat.open", "radio_ui")
        compare(t.count, 2)
        const card = findChild(t, "notificationToast.0")
        verify(card.fromBasecamp)
        compare(card.senderName, "Basecamp")
        compare(card.notification.body, "Radio asked to chat.open.")
        compare(card.actionText, "Manage")
        // Seen elsewhere changes only the apps' toasts.
        fakeCenter.items = []
        fakeCenter.itemsChanged()
        compare(t.count, 1)
        // A newer intent notice replaces it; its Manage opens the rule.
        fakeHost.intentSwitched("Chat", "chat.open", "Radio")
        compare(t.count, 1)
        compare(findChild(t, "notificationToast.0").notification.title, "Switching to Chat")
        fakeHost.intentBlocked("Radio", "chat.open", "radio_ui")
        const action = findChild(t, "notificationToast.0.action")
        verify(action && action.visible)
        mouseClick(action)
        compare(fakeHost.shown.intent, "chat.open")
        compare(fakeHost.shown.requester, "radio_ui")
        compare(t.count, 0)
        // A failed link is an error: it stays until closed.
        fakeHost.linkFailed("No app opens it.")
        compare(findChild(t, "notificationToast.0").notification.level, "error")
    }

    function test_an_apps_action_shows_on_its_toast_and_opens_the_app() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem)
        post(Object.assign(note("n1", "radio_ui", "warning"), { action: "Claim" }))
        const action = findChild(t, "notificationToast.0.action")
        verify(action && action.visible)
        compare(action.text, "Claim")
        mouseClick(action)
        // The button is the center's activateAction (an intent button asks for
        // its intent; a plain one opens the app, NotificationCenter decides).
        compare(fakeCenter.actionId, "n1")
    }

    // A core module's notification: the name the host read (senderName), not
    // the module's own name, on the toast.
    function test_a_core_modules_toast_shows_its_display_name() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem)
        post(Object.assign(note("n1", "rln_notify_stub", "warning"),
                           { senderName: "Messaging membership", action: "Get a membership" }))
        const card = findChild(t, "notificationToast.0")
        compare(card.senderName, "Messaging membership")
        mouseClick(findChild(t, "notificationToast.0.action"))
        compare(fakeCenter.actionId, "n1")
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

    function test_muted_toasts_do_not_appear_and_muting_clears_them() {
        const t = createTemporaryObject(toastsComp, testCase.Window.window.contentItem)
        post(note("n1", "radio_ui", "warning"))
        compare(t.count, 1)
        t.muted = true
        compare(t.count, 0)
        post(note("n2", "radio_ui", "error"))
        compare(t.count, 0)
        t.muted = false
        post(note("n3", "radio_ui", "warning"))
        compare(t.count, 1)
    }
}
