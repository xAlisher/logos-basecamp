import QtQuick
import QtTest

import Logos.Theme

// Directory import, not `import Basecamp.Shell` — see tst_IntentInstallDialog.
import "../../src/Basecamp/Shell"

// The desktop layout's dock (src/DesktopArea.h): Home and the shell's views,
// then the installed apps; a dot per open window, wider for the front one; a
// badge on an app with something unseen. Data in, signals out.
TestCase {
    id: testCase
    name: "DockPanel"
    width: 1280
    height: 200
    visible: true
    when: windowShown

    property var backend: QtObject {
        property var launcherApps: [
            { name: "wallet_ui", displayName: "Wallet", iconPath: "" },
            { name: "chat_ui", displayName: "Chat", iconPath: "" }
        ]
        property var loadingModules: ["chat_ui"]
    }

    Component {
        id: dockComp
        DockPanel {}
    }

    Component {
        id: spyComp
        SignalSpy {}
    }

    function makeDock() {
        const dock = createTemporaryObject(dockComp, testCase)
        verify(dock)
        waitForRendering(dock)
        return dock
    }

    function test_lists_home_the_shell_views_and_the_apps() {
        const dock = makeDock()
        for (const key of ["new:1", "sys:applications", "sys:packages", "sys:settings"])
            verify(findChild(dock, "dock." + key), key)
        verify(findChild(dock, "dock.app.wallet_ui"))
        verify(findChild(dock, "dock.app.chat_ui"))
        verify(dock.width > 6 * dock.pitch, "every item fits in the panel")
    }

    // An app without an icon still shows a tile (its monogram), never a blank.
    function test_an_app_without_an_icon_shows_its_tile() {
        const dock = makeDock()
        const tile = findChild(dock, "dock.tile.wallet_ui")
        verify(tile, "an app's tile")
        verify(tile.visible)
        compare(tile.label, "Wallet", "the monogram comes from the app's name, as on home")
        const glyph = findChild(dock, "dock.glyph.wallet_ui")
        verify(!glyph || !glyph.visible, "no blank glyph tile for an app")
    }

    function test_dots_mark_open_windows_and_the_front_one() {
        const dock = makeDock()
        dock.openKeys = ["wallet_ui", "sys:settings"]
        dock.activeKey = "wallet_ui"
        const wallet = findChild(dock, "dock.dot.wallet_ui")
        const settings = findChild(dock, "dock.dot.sys:settings")
        verify(wallet.visible)
        verify(settings.visible)
        verify(!findChild(dock, "dock.dot.chat_ui").visible)
        tryVerify(() => wallet.width > settings.width, 1000, "the front window's dot is wider")
    }

    function test_attention_shows_except_on_the_front_app() {
        const dock = makeDock()
        dock.attentionKeys = ["wallet_ui", "chat_ui"]
        dock.activeKey = "wallet_ui"
        verify(!findChild(dock, "dock.attention.wallet_ui").visible)
        verify(findChild(dock, "dock.attention.chat_ui").visible)
    }

    function test_clicks_ask_for_what_to_open() {
        const dock = makeDock()
        const home = createTemporaryObject(spyComp, testCase, { target: dock, signalName: "homeRequested" })
        const system = createTemporaryObject(spyComp, testCase, { target: dock, signalName: "openSystemApp" })
        const launch = createTemporaryObject(spyComp, testCase, { target: dock, signalName: "launchApp" })
        mouseClick(findChild(dock, "dock.new:1"))
        compare(home.count, 1)
        mouseClick(findChild(dock, "dock.sys:settings"))
        compare(system.count, 1)
        compare(system.signalArguments[0][0], "sys:settings")
        mouseClick(findChild(dock, "dock.app.wallet_ui"))
        compare(launch.count, 1)
        compare(launch.signalArguments[0][0], "wallet_ui")
    }
}
