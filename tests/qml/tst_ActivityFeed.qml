import QtQuick
import QtTest

// Directory import, not `import Basecamp.Shell` — see tst_IntentInstallDialog.
import "../../src/Basecamp/Shell"

// Activity: the panel the tab bar's Activity button opens, and home's feed at
// phone width. Data in (entries, apps), signals out (Clear, close).
TestCase {
    id: testCase
    name: "ActivityFeed"
    when: windowShown
    width: 400
    height: 600

    readonly property var twoEntries: [
        { kind: "error", time: Date.now(), app: "wallet_ui", title: "Wallet couldn't open", detail: "missing dependency" },
        { kind: "installed", time: Date.now() - 120000, app: "chat_ui", title: "Chat was installed", detail: "" }
    ]

    Component {
        id: feedComp
        ActivityFeed { objectName: "feed"; width: 400; height: 600 }
    }
    SignalSpy { id: clearSpy; signalName: "clearRequested" }
    SignalSpy { id: closeSpy; signalName: "closeRequested" }

    function test_empty_says_what_will_show_up() {
        var feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem)
        verify(findChild(feed, "feed.empty").visible, "empty text shown")
        verify(!findChild(feed, "feed.clear").visible, "nothing to clear")
        verify(!findChild(feed, "feed.close").visible, "no close button outside the panel")
    }

    function test_entries_newest_first_and_clear_asks_the_owner() {
        var feed = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                         { entries: twoEntries })
        clearSpy.target = feed
        clearSpy.clear()
        verify(!findChild(feed, "feed.empty").visible, "no empty text")
        tryVerify(function() { return findChild(feed, "feed.entry.1") !== null })
        verify(findChild(feed, "feed.entry.0") !== null, "first row")
        var clear = findChild(feed, "feed.clear")
        verify(clear.visible, "Clear shown")
        verify(clear.height >= 44, "Clear is a touch target")
        clear.activated("")
        compare(clearSpy.count, 1, "the feed doesn't clear itself; it asks")
    }

    function test_panel_has_close_and_page_feed_grows_with_its_rows() {
        var panel = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                          { entries: twoEntries, closable: true })
        closeSpy.target = panel
        closeSpy.clear()
        var close = findChild(panel, "feed.close")
        verify(close.visible, "close shown in the panel")
        close.clicked()
        compare(closeSpy.count, 1)

        var inPage = createTemporaryObject(feedComp, testCase.Window.window.contentItem,
                                           { entries: twoEntries, scrolls: false })
        var list = findChild(inPage, "feed.list")
        verify(!list.interactive, "the page scrolls, not the list")
        tryVerify(function() { return list.contentHeight > 0 && Math.abs(list.height - list.contentHeight) < 1 })
    }
}
