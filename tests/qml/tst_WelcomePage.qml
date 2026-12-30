import QtQuick
import QtTest

import Logos.Theme
import Basecamp.Backend
import BasecampTests

import "../../shell-common/Basecamp/Home"
import "FitChecks.js" as FitChecks

// The welcome page from a phone to a desktop: the margins are the page's,
// the two cards sit side by side while both keep their width (LogosCardGrid),
// the greeting steps down with a phone's titles (displayText) and wraps where
// it must, and Recently Closed wraps instead of running off the side. The
// desktop looks as it did. It reads only the home service it is handed, and
// asks that service for everything (home_boundary_test.cpp keeps it so).
TestCase {
    id: testCase
    name: "WelcomePage"
    width: 1280
    height: 800
    visible: true
    when: windowShown

    readonly property string repo: "https://example.test/logos-repo.json"

    function app(name, displayName, type) {
        return { name: name, repositoryUrl: repo, displayName: displayName,
                 description: displayName + " for Logos.", category: "Apps",
                 type: type, versions: [{ version: "1.0.0" }] }
    }

    TestAppsModel { id: apps }

    // Home's part of Basecamp's API, as the page reads it. Its search is the
    // service's (AppsFilterProxy), over the test's catalogue.
    property var home: QtObject {
        property var recentlyClosedApps: [
            { name: "wallet_ui", displayName: "Wallet" }, { name: "chat_ui", displayName: "Chat" },
            { name: "storage_ui", displayName: "Storage" }, { name: "notes_ui", displayName: "Notes" },
            { name: "mail_ui", displayName: "Mail" }]
        property var installedApps: []
        property bool installedAppsKnown: true
        property bool welcomeClosed: true
        property bool catalogAvailable: true
        property bool catalogLoading: false
        property var asked: []
        function search(query, kind) {
            return searchComp.createObject(null, {
                sourceModel: apps, typeFilter: kind === "app" ? "ui_qml" : "core", searchText: query })
        }
        function ask(what) { asked = asked.concat([what]); return true }
        function refreshCatalog() { return ask("refreshCatalog") }
        function openApp(name, repositoryUrl) { return ask("openApp " + name + " " + repositoryUrl) }
        function reopenApp(name) { return ask("reopenApp " + name) }
        function showPackage(name, repositoryUrl) { return ask("showPackage " + name + " " + repositoryUrl) }
        function installPackage(name, repositoryUrl) { return ask("installPackage " + name + " " + repositoryUrl) }
        function installApp(name, repositoryUrl) { return ask("installApp " + name + " " + repositoryUrl) }
        function closeWelcome() { welcomeClosed = true; return ask("closeWelcome") }
        function discoverApps() { return ask("discoverApps") }
        function managePackages() { return ask("managePackages") }
        function showAllResults(kind, query) { return ask("showAllResults " + kind + " " + query) }
        function openSettings() { return ask("openSettings") }
    }

    Component { id: pageComp; WelcomePage { home: testCase.home } }
    Component { id: searchComp; AppsFilterProxy {} }

    function initTestCase() {
        const rows = []
        for (const n of ["Wallet", "Chat", "Storage", "Notes", "Mail", "Swap", "Calendar"])
            rows.push(app(n.toLowerCase() + "_ui", n, "ui_qml"))
        rows.push(app("waku_module", "Waku", "core"))
        apps.setCatalog(rows)
    }

    function init() {
        failOnWarning(/Binding loop/)
        // Nothing but `home`: no global backend to fall back on.
        failOnWarning(/ReferenceError|TypeError/)
        home.asked = []
        home.catalogAvailable = true
        home.installedApps = installed(3)
        home.installedAppsKnown = true
        home.welcomeClosed = true
        apps.uninstallAll()
    }

    function cleanup() {
        Theme.viewWidth = 0
        Theme.hasKeyboard = true
    }

    // The first is Recently Closed's Wallet; the others' names are too long.
    function installed(count) {
        const rows = []
        for (let i = 0; i < count; ++i)
            rows.push(i === 0 ? { name: "wallet_ui", displayName: "Wallet" }
                              : { name: "app_" + i, displayName: "An app with quite a long name, number " + i })
        return rows
    }

    function makePage(w, launcher) {
        Theme.viewWidth = w
        const page = createTemporaryObject(pageComp, testCase,
                                           { width: w, height: testCase.height, launcher: launcher === true })
        verify(page)
        waitForRendering(page)
        return page
    }

    function find(page, name) {
        const item = findChild(page, name)
        verify(item, name)
        return item
    }

    function at(item, page) {
        return item.mapToItem(page, 0, 0)
    }

    // ── Nothing past the sides ──

    // A page taller than its view scrolls to its end: on a phone the cards
    // stack and the recents wrap, and below the first screen was unreachable.
    function test_a_phone_page_scrolls_to_its_end() {
        Theme.viewWidth = 390
        const page = createTemporaryObject(pageComp, testCase, { width: 390, height: 600 })
        waitForRendering(page)
        const scroller = find(page, "welcomePage.scroller")
        const flick = scroller.contentItem
        verify(flick.contentHeight > scroller.height, "content " + flick.contentHeight + " in " + scroller.height)
        flick.contentY = flick.contentHeight - flick.height
        waitForRendering(page)
        const recents = find(page, "welcomePage.recentApps")
        const bottom = recents.mapToItem(scroller, 0, recents.height).y
        verify(bottom <= scroller.height + 0.5, "the recents' end in view, at " + bottom)
    }

    function test_fits_data() {
        const out = []
        for (const w of [360, 390, 600, 700, 900, 1280])
            for (const searching of [false, true])
                out.push({ tag: w + (searching ? " searching" : ""), width: w, searching: searching })
        return out
    }

    function test_fits(data) {
        const page = makePage(data.width)
        if (data.searching) {
            find(page, "welcomePage.search").text = "a"
            waitForRendering(page)
        }
        const over = FitChecks.overflow(page)
        compare(over.map(item => FitChecks.describe(item, page)).join("; "), "", "past the sides")
    }

    // ── Desktop: as it was ──

    function test_desktop() {
        const page = makePage(1280)
        const greeting = find(page, "welcomePage.greeting")
        compare(greeting.font.pixelSize, 40, "as it was")
        compare(greeting.lineCount, 1)
        const discover = find(page, "welcomePage.discoverApplications")
        const manage = find(page, "welcomePage.managePackages")
        compare(at(manage, page).y, at(discover, page).y, "side by side")
        compare(at(manage, page).x - (at(discover, page).x + discover.width), 24, "24 apart")
        const recent = find(page, "welcomePage.recentApps")
        compare(recent.children.length - 1, 5, "five recent apps")
        for (let i = 1; i < 5; ++i)
            compare(recent.children[i].y, recent.children[0].y, "in one row")
        compare(at(recent.children[0], page).x, at(discover, page).x, "the first tile from the column's start")
        compare(discover.height, 136, "the cards as they were")
        launcherTiles(page)
        verify(find(page, "welcomePage.search").shortcutItem.visible, "Ctrl+K, with a keyboard")
    }

    // The recent apps are a launcher's tiles at every width, as Alisher's New
    // tab page has them: 80 px, their names in secondaryText.
    function launcherTiles(page) {
        const wallet = find(page, "welcomePage.recent.wallet_ui")
        compare(wallet.tileSize, 80)
        compare(findChild(wallet, "appGridDelegate.label").font.pixelSize, Theme.typography.secondaryText)
    }

    // ── Phone ──

    // The greeting takes a phone's title size, on one line with its badge;
    // the cards are one above the other.
    function test_phone() {
        const page = makePage(390)
        const greeting = find(page, "welcomePage.greeting")
        compare(greeting.font.pixelSize, 28, "a phone's display size")
        compare(greeting.lineCount, 1)
        const discover = find(page, "welcomePage.discoverApplications")
        const manage = find(page, "welcomePage.managePackages")
        compare(at(manage, page).x, at(discover, page).x, "one above the other")
        verify(at(manage, page).y > at(discover, page).y)
        compare(at(discover, page).x, Theme.pageMargin(390), "the page's margin")
        compare(discover.width, 390 - 2 * Theme.pageMargin(390))
        compare(discover.height, Math.round(136 * Theme.typography.panelTitleText / 24),
                "the cards step down with the titles")
        verify(discover.height < 136)
        verify(at(greeting, page).y <= Theme.spacing.xlarge + 0.5, "near the top, at " + at(greeting, page).y)
        launcherTiles(page)
        const hint = find(page, "welcomePage.search").shortcutItem
        verify(hint.visible, "Ctrl+K in a desktop window as narrow as a phone, which has a keyboard")
        Theme.hasKeyboard = false
        verify(!hint.visible, "none on a phone, which has no keyboard")
    }

    // Recently Closed wraps rather than run off the side.
    function test_phone_recently_closed_wraps() {
        const page = makePage(390)
        const recent = find(page, "welcomePage.recentApps")
        const tiles = []
        for (let i = 0; i < recent.children.length; ++i)
            if (recent.children[i].objectName.startsWith("welcomePage.recent."))
                tiles.push(recent.children[i])
        compare(tiles.length, 5)
        verify(tiles[tiles.length - 1].y > tiles[0].y, "on more than one row")
        for (const t of tiles)
            verify(at(t, page).x + t.width <= 390, t.objectName + " inside")
        compare(at(tiles[0], page).x, Theme.pageMargin(390), "the first tile at the page's margin")
    }

    // ── What the page asks of Home's service ──

    function tile(item, name) {
        if (!item) return null
        if (item.appData && item.appData.name === name) return item
        for (let i = 0; i < item.children.length; ++i) {
            const found = tile(item.children[i], name)
            if (found) return found
        }
        return null
    }

    function search(page, text) {
        find(page, "welcomePage.search").text = text
        waitForRendering(page)
    }

    function test_the_cards_and_recents_ask_home() {
        const page = makePage(1280)
        find(page, "welcomePage.discoverApplications").clicked()
        find(page, "welcomePage.managePackages").clicked()
        find(page, "welcomePage.recent.chat_ui").appClicked("chat_ui", "")
        compare(home.asked, ["discoverApps", "managePackages", "reopenApp chat_ui"])
    }

    // The first query reads the catalogue; the results are home's search,
    // an app's row by kind "app" and a package's by "package".
    function test_a_search_asks_home() {
        const page = makePage(1280)
        search(page, "wal")
        compare(home.asked, ["refreshCatalog"])
        const appsRow = find(page, "welcomePage.results.apps")
        const packagesRow = find(page, "welcomePage.results.packages")
        verify(appsRow.visible, "the apps' row")
        compare(appsRow.matches, 1)
        verify(!packagesRow.visible, "no package is called wal")

        tile(appsRow, "wallet_ui").appClicked("wallet_ui", repo)
        compare(home.asked, ["refreshCatalog", "openApp wallet_ui " + repo])

        search(page, "waku")
        verify(packagesRow.visible, "the packages' row")
        // Not installed: installed through Package Manager, from the tile's
        // repository (two can publish one name).
        tile(packagesRow, "waku_module").appClicked("waku_module", repo)
        compare(home.asked[home.asked.length - 1], "installPackage waku_module " + repo)
        apps.install("waku_module", "1.0.0", "user")
        waitForRendering(page)
        // Installed now, on the row already shown: Package Manager shows it.
        tile(packagesRow, "waku_module").appClicked("waku_module", repo)
        compare(home.asked[home.asked.length - 1], "showPackage waku_module " + repo)
    }

    // A narrow page has room for two tiles: the rest are behind "show all",
    // which home answers.
    function test_show_all_asks_home() {
        const page = makePage(390)
        search(page, "a")
        const appsRow = find(page, "welcomePage.results.apps")
        const more = find(appsRow, "welcomePage.showAll")
        verify(more.visible, "more apps than tiles")
        more.clicked()
        compare(home.asked[home.asked.length - 1], "showAllResults app a")
    }

    // Each query is a new model, so the row makes only the tiles that fit:
    // it made one per match, hid the rest, and did it again on every key.
    function test_a_row_makes_only_the_tiles_that_fit() {
        const page = makePage(390)
        search(page, "a")
        const appsRow = find(page, "welcomePage.results.apps")
        verify(appsRow.matches > appsRow.slots, appsRow.matches + " matches, " + appsRow.slots + " tiles")
        const made = []
        const walk = (item) => {
            if (item.appData) { made.push(item); return }
            for (let i = 0; i < item.children.length; ++i) walk(item.children[i])
        }
        walk(appsRow)
        compare(made.length, appsRow.slots)
        for (const t of made) verify(t.visible, t.appData.name + " shown")
    }

    // The chips narrow the results by kind; clearing ends the search.
    function test_the_chips_narrow_by_kind() {
        const page = makePage(1280)
        search(page, "a")
        const appsRow = find(page, "welcomePage.results.apps")
        verify(appsRow.visible)
        find(page, "welcomePage.filterPackages").clicked()
        verify(!appsRow.visible, "packages only")
        find(page, "welcomePage.filterPackages").clicked()
        verify(appsRow.visible, "both again")
        page.clearSearch()
        waitForRendering(page)
        verify(!find(page, "welcomePage.searchResults").visible)
    }

    // No catalogue: nothing to search or discover.
    function test_without_a_catalogue() {
        home.catalogAvailable = false
        const page = makePage(1280)
        verify(!find(page, "welcomePage.scroller").visible)
        verify(find(page, "welcomePage.noApps").visible)
    }

    // ── In a shell with no launcher of its own ──

    function toTheEnd(page) {
        const flick = find(page, "welcomePage.scroller").contentItem
        flick.contentY = Math.max(0, flick.contentHeight - flick.height)
        waitForRendering(page)
    }

    // A shell with a sidebar has both there: its page is as it was.
    function test_a_shell_with_a_launcher_keeps_its_page() {
        const page = makePage(1280)
        verify(!find(page, "welcomePage.allApps").visible, "no All Apps")
        verify(!find(page, "welcomePage.settings").visible, "no Settings")
        const search = find(page, "welcomePage.search")
        compare(search.width, find(page, "welcomePage.actions").width, "the search over the whole column")
    }

    function test_the_launcher_opens_every_app_and_settings() {
        const page = makePage(1280, true)
        const all = find(page, "welcomePage.allApps")
        verify(all.visible)
        const recents = find(page, "welcomePage.recentlyClosed")
        verify(at(all, page).y >= at(recents, page).y + recents.height, "below Recently Closed")
        compare(find(page, "welcomePage.settings").Accessible.name, "Settings", "only an icon to see")
        mouseClick(find(page, "welcomePage.settings"))
        // As the sidebar opens it: without the catalogue, which openApp reads.
        toTheEnd(page)
        mouseClick(find(page, "welcomePage.app.wallet_ui"))
        compare(home.asked, ["openSettings", "reopenApp wallet_ui"])

        // It follows what is installed, and says nothing of apps with none.
        home.installedApps = []
        verify(!all.visible)
        home.installedApps = installed(2)
        verify(all.visible)
        find(page, "welcomePage.app.app_1")
    }

    function test_a_finger_opens_an_app_and_settings() {
        const page = makePage(390, true)
        for (const name of ["welcomePage.settings", "welcomePage.app.wallet_ui"]) {
            const item = find(page, name)
            if (name !== "welcomePage.settings") toTheEnd(page)
            const finger = touchEvent(item)
            finger.press(0, item).commit()
            finger.release(0, item).commit()
        }
        tryCompare(home, "asked", ["openSettings", "reopenApp wallet_ui"])
    }

    // An app that opens, closes, comes or goes changes its own tile. The
    // others stay as they are, with the keyboard and a press on them.
    function test_the_launchers_tiles_stay_data() {
        const all = installed(3)
        return [{ tag: "one opened", now: all.map(row => Object.assign({ isLoaded: row.name === "app_2" }, row)) },
                { tag: "one installed", now: [{ name: "a_ui", displayName: "A new app" }].concat(all) },
                { tag: "one removed", now: all.filter(row => row.name !== "app_1") },
                { tag: "one renamed", now: all.map(row => row.name === "app_1" ? { name: "app_1", displayName: "Zebra" } : row) }]
    }

    function test_the_launchers_tiles_stay(data) {
        const page = makePage(1280, true)
        toTheEnd(page)
        const tile = find(page, "welcomePage.app.wallet_ui")
        tile.forceActiveFocus(Qt.TabFocusReason)
        mousePress(tile)
        home.installedApps = data.now
        compare(find(page, "welcomePage.app.wallet_ui"), tile, "the same tile")
        verify(tile.activeFocus, "the keyboard keeps its place")
        waitForRendering(page)
        mouseRelease(tile)
        compare(home.asked, ["reopenApp wallet_ui"], "the press is not lost")

        const all = find(page, "welcomePage.allApps")
        const shown = data.now.slice().sort((a, b) => a.displayName < b.displayName ? -1 : 1)
        compare(shown.map(row => find(all, "welcomePage.app." + row.name).Accessible.name),
                shown.map(row => row.displayName))
        const places = shown.map(row => find(all, "welcomePage.app." + row.name).x)
        compare(places, places.slice().sort((a, b) => a - b), "in order")
        compare(findChild(all, "welcomePage.app.app_1") !== null, data.now.some(row => row.name === "app_1"))
    }

    // One finds an app by the name its tile shows; the service has them by
    // module name.
    function test_the_launcher_sorts_by_the_name_shown() {
        home.installedApps = [{ name: "a_ui", displayName: "Radio" }, { name: "b_ui", displayName: "chat" },
                              { name: "mail_ui", displayName: "" }, { name: "z_ui", displayName: "Books" }]
        const all = find(makePage(1280, true), "welcomePage.allApps")
        const order = ["z_ui", "b_ui", "mail_ui", "a_ui"].map(name => find(all, "welcomePage.app." + name).x)
        compare(order, order.slice().sort((a, b) => a - b))
    }

    function test_a_search_takes_the_launchers_place() {
        const page = makePage(1280, true)
        search(page, "wal")
        verify(!find(page, "welcomePage.allApps").visible)
        verify(!find(page, "welcomePage.settings").visible)
        page.clearSearch()
        verify(find(page, "welcomePage.allApps").visible)
        verify(find(page, "welcomePage.settings").visible)
    }

    // No sidebar to open an app from, so the page still offers its apps.
    function test_the_launcher_without_a_catalogue() {
        home.catalogAvailable = false
        const page = makePage(1280, true)
        verify(find(page, "welcomePage.app.wallet_ui").visible)
        verify(!find(page, "welcomePage.search").visible, "nothing to search")
        verify(!find(page, "welcomePage.actions").visible, "nothing to discover")
        verify(!find(page, "welcomePage.noApps").visible, "no word of a sidebar")
        // Nor to type into: what one types would hide the apps and Settings.
        keyClick(Qt.Key_W)
        keyClick(Qt.Key_K, Qt.ControlModifier)
        keyClick(Qt.Key_W)
        verify(find(page, "welcomePage.app.wallet_ui").visible && find(page, "welcomePage.settings").visible)
        const settings = find(page, "welcomePage.settings")
        const allApps = find(page, "welcomePage.allApps")
        compare(at(settings, page).x + settings.width, at(allApps, page).x + allApps.width, "at the column's end")
        mouseClick(settings)
        compare(home.asked, ["openSettings"])
    }

    // Tab goes through the tiles, each marked and scrolled into view as it is
    // reached; Enter or Space opens the one it is at, on every platform.
    function test_the_keyboard_opens_an_app_data() {
        return [{ tag: "Enter", key: Qt.Key_Return }, { tag: "keypad's Enter", key: Qt.Key_Enter },
                { tag: "Space", key: Qt.Key_Space }]
    }

    function test_the_keyboard_opens_an_app(data) {
        home.installedApps = installed(40)
        const page = makePage(1280, true)
        const marked = (name) => find(find(page, name), "appGridDelegate.focusRing").visible
        find(page, "welcomePage.search").textInput.forceActiveFocus()
        for (let i = 0; i < 3 + 5; ++i) keyClick(Qt.Key_Tab)   // Settings, the cards, the recents
        verify(marked("welcomePage.recent.mail_ui"), "the last recent app")
        compare(find(page, "welcomePage.recent.mail_ui").Accessible.name, "Mail", "said by a screen reader")

        // Sorted by name, Wallet is the last.
        const last = find(page, "welcomePage.app.wallet_ui")
        verify(at(last, page).y > page.height, "the last app below the window")
        for (let i = 0; i < 40; ++i) keyClick(Qt.Key_Tab)
        verify(marked("welcomePage.app.wallet_ui") && !marked("welcomePage.recent.mail_ui"))
        verify(at(last, page).y >= 0 && at(last, page).y + last.height <= page.height + 0.5, "in view")
        keyClick(data.key)
        compare(home.asked, ["reopenApp wallet_ui"])

        // And back up, past the first one in the window.
        for (let i = 0; i < 40 + 5; ++i) keyClick(Qt.Key_Backtab)
        const packages = find(page, "welcomePage.managePackages")
        verify(packages.activeFocus)
        verify(at(packages, page).y >= 0, "in view")
    }

    function test_the_launcher_fits_data() {
        const out = []
        for (const w of [360, 390, 600, 700, 900, 1280])
            for (const count of [0, 1, 40])
                for (const catalogue of [true, false])
                    out.push({ tag: w + ", " + count + " apps" + (catalogue ? "" : ", no catalogue"),
                               width: w, count: count, catalogue: catalogue })
        return out
    }

    function test_the_launcher_fits(data) {
        home.installedApps = installed(data.count)
        home.catalogAvailable = data.catalogue
        const page = makePage(data.width, true)
        const over = FitChecks.overflow(page)
        compare(over.map(item => FitChecks.describe(item, page)).join("; "), "", "past the sides")
        const settings = find(page, "welcomePage.settings")
        verify(settings.width >= Theme.size.touchTarget && settings.height >= Theme.size.touchTarget)
        if (data.count === 0) return
        // The last app can be reached.
        toTheEnd(page)
        const last = find(page, "welcomePage.app." + home.installedApps[data.count - 1].name)
        verify(at(last, page).y + last.height <= page.height + 0.5, "the last app in view")
    }

    // ── The welcome, until it is closed ──

    readonly property var tiles: ["node", "chat", "files", "apps"]

    function welcomePage(w) {
        home.welcomeClosed = false
        return makePage(w, true)
    }

    function welcomeButton(page, tile) {
        return find(page, "welcomePage.welcome." + tile + ".button")
    }

    // The button says what a click does: an installed app opens, as from its
    // tile; App Manager shows one that isn't, to install.
    function test_the_welcome_opens_or_gets() {
        home.installedApps = [{ name: "chat_ui", displayName: "Chat" }]
        const page = welcomePage(1280)
        verify(find(page, "welcomePage.welcome").visible)
        compare(tiles.map(tile => welcomeButton(page, tile).text), ["Get", "Open", "Get", "Browse"])
        for (const tile of tiles) mouseClick(welcomeButton(page, tile))
        compare(home.asked, ["installApp blockchain_ui ", "reopenApp chat_ui", "installApp storage_ui ",
                             "discoverApps"])
        // Installed meanwhile.
        home.installedApps = [{ name: "storage_ui" }]
        compare(tiles.map(tile => welcomeButton(page, tile).text), ["Get", "Get", "Open", "Browse"])
        verify(welcomeButton(page, "chat").Accessible.name.includes("Chat privately"), "said with what it is for")
    }

    // At the start Basecamp hasn't read what is installed: no Get for an app
    // that may be. The page doesn't move when it has.
    function test_the_welcome_waits_for_what_is_installed() {
        home.installedApps = []
        home.installedAppsKnown = false
        const page = welcomePage(1280)
        const chat = welcomeButton(page, "chat")
        verify(!chat.enabled && chat.opacity === 0, "nothing said")
        const place = at(chat, page), height = find(page, "welcomePage.welcome").height
        mouseClick(chat)
        compare(home.asked, [])
        verify(welcomeButton(page, "apps").enabled, "needs no app")
        // Already listed, it is installed.
        home.installedApps = [{ name: "chat_ui" }]
        verify(chat.enabled && chat.opacity === 1)
        compare(chat.text, "Open")
        home.installedApps = []
        home.installedAppsKnown = true
        verify(chat.enabled && chat.opacity === 1)
        compare(chat.text, "Get")
        waitForRendering(page)
        compare(at(chat, page), place)
        compare(find(page, "welcomePage.welcome").height, height)
    }

    // Nor is a screen reader told so.
    function test_the_welcome_waits_with_a_screen_reader() {
        home.installedApps = []
        home.installedAppsKnown = false
        const page = welcomePage(1280)
        const gets = () => screenReader.names(page).filter(name => name.startsWith("Get:"))
        verify(screenReader.names(page).includes("Browse: Browse apps"))
        compare(gets(), [])
        home.installedAppsKnown = true
        compare(gets(), ["Get: Run a node", "Get: Chat privately", "Get: Keep files"])
    }

    // Nothing to get apps from: only what is installed.
    function test_the_welcome_without_a_catalogue() {
        home.catalogAvailable = false
        home.installedApps = [{ name: "chat_ui" }]
        const page = welcomePage(1280)
        compare(tiles.filter(tile => find(page, "welcomePage.welcome." + tile).visible), ["chat"])
        compare(welcomeButton(page, "chat").text, "Open")
        home.installedApps = [{ name: "mail_ui" }]
        verify(!find(page, "welcomePage.welcome").visible, "no heading over nothing")
    }

    function test_the_welcome_closes() {
        const page = welcomePage(1280)
        const welcome = find(page, "welcomePage.welcome")
        const close = find(page, "welcomePage.welcome.close")
        verify(close.Accessible.name.length > 0, "said by a screen reader")
        mouseClick(close)
        compare(home.asked, ["closeWelcome"])
        verify(!welcome.visible)
        // The apps take its place.
        verify(find(page, "welcomePage.allApps").visible)
        // Closed for every page, and for the next start's.
        verify(!find(makePage(1280, true), "welcomePage.welcome").visible)
    }

    function test_the_welcome_is_not_everywhere() {
        const page = welcomePage(1280)
        search(page, "wal")
        verify(!find(page, "welcomePage.welcome").visible, "not beside results")
        page.clearSearch()
        verify(find(page, "welcomePage.welcome").visible)
        verify(!find(makePage(1280), "welcomePage.welcome").visible, "today's shell has none")
    }

    // Tab goes from the cards through the welcome to the apps; Enter closes it,
    // and Tab goes on from there.
    function test_the_keyboard_reaches_the_welcome() {
        const page = welcomePage(1280)
        find(page, "welcomePage.managePackages").forceActiveFocus(Qt.TabFocusReason)
        const inTurn = ["close"].concat(tiles.map(tile => tile + ".button"))
        for (const name of inTurn) {
            keyClick(Qt.Key_Tab)
            const item = find(page, "welcomePage.welcome." + name)
            verify(item.activeFocus, name)
            if (name === "close") verify(item.backgroundItem.visible, "the × shows it")
            verify(at(item, page).y + item.height <= page.height + 0.5, name + " in view")
        }
        find(page, "welcomePage.welcome.close").forceActiveFocus(Qt.TabFocusReason)
        keyClick(Qt.Key_Return)
        verify(!find(page, "welcomePage.welcome").visible)
        keyClick(Qt.Key_Tab)
        verify(find(page, "welcomePage.recent.wallet_ui").activeFocus, "on to the recent apps")
    }

    function test_the_welcome_fits_data() {
        const out = []
        for (const w of [360, 390, 600, 700, 900, 1280])
            for (const catalogue of [true, false])
                out.push({ tag: w + (catalogue ? "" : ", no catalogue"), width: w, catalogue: catalogue })
        return out
    }

    function test_the_welcome_fits(data) {
        home.catalogAvailable = data.catalogue
        home.installedApps = [{ name: "blockchain_ui" }, { name: "storage_ui" }]
        const page = welcomePage(data.width)
        const over = FitChecks.overflow(page)
        compare(over.map(item => FitChecks.describe(item, page)).join("; "), "", "past the sides")
        const shown = tiles.filter(tile => data.catalogue || tile === "node" || tile === "files")
        const places = shown.map(tile => at(find(page, "welcomePage.welcome." + tile), page))
        compare(places[0].y === places[1].y, data.width >= 700, "two in a row where they fit")
        for (const tile of shown) {
            const button = welcomeButton(page, tile)
            verify(button.width >= Theme.size.touchTarget && button.height >= Theme.size.touchTarget, tile)
        }
        const close = find(page, "welcomePage.welcome.close")
        verify(close.width >= Theme.size.touchTarget && close.height >= Theme.size.touchTarget, "×")
    }
}
