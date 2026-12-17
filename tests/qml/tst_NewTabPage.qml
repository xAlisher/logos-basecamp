import QtQuick
import QtTest

import Logos.Theme

// Directory import, not `import Basecamp.Shell` — see tst_IntentInstallDialog.
import "../../src/Basecamp/Shell"

// Home's search as an address bar and its Welcome card
// (docs/experiments/OBJECTS.md "Search", MOBILE.md "Welcome"). Wider than a
// phone: one row with the search, Basecamp's own apps and Edit home; typing
// opens a dropdown over the page without replacing it; Up, Down, Enter, Esc
// (which keeps the text), a click outside; Show all opens the full results
// page. A phone keeps its full-page results. Welcome: on a fresh home, at the
// top; Open or Install from what is really installed; hidden stays hidden
// across a restart; Edit home shows it again.
TestCase {
    id: testCase
    name: "NewTabPage"
    width: 1280
    height: 800
    visible: true
    when: windowShown

    // The host's objects, as MainContainer gives them to the page.
    property var backend: QtObject {
        property var launcherApps: [
            { name: "wallet_ui", displayName: "Wallet", iconPath: "", isLoaded: true },
            { name: "chat_ui", displayName: "Chat", iconPath: "", isLoaded: false }
        ]
        property var loadingModules: []
        property var recentlyClosedApps: []
        property int objectsRevision: 0
        property var notifications: null
        property bool appsLoading: false
        property int catalogRequests: 0
        function requestCatalog() { catalogRequests++ }
        function searchObjects(q, opts, max) {
            const all = [{ id: "o1", app: "wallet_ui", type: "transaction", title: "Wages to Station Fund",
                           subtitle: "Sent", icon: "", iconFullBleed: false }]
            return q.toLowerCase().indexOf("wa") === 0 ? all.slice(0, max) : []
        }
        function objectCounts(q) { return { types: [{ type: "transaction", count: 1 }] } }
        function appsWithType(type) { return [{ app: "wallet_ui" }] }
        function homeFeed(max) { return { rows: [], total: 0 } }
        function markObjectsSeen(refs) {}
        // Home widgets apps provide: what the host's WidgetStore gives, and the buttons sent.
        property var appWidgets: []
        property var widgetActions: []
        function widgetAction(app, widget, action) { widgetActions = widgetActions.concat([[app, widget, action]]) }
    }
    readonly property var baseApps: [
        { name: "wallet_ui", displayName: "Wallet", iconPath: "", isLoaded: true },
        { name: "chat_ui", displayName: "Chat", iconPath: "", isLoaded: false }
    ]
    property var homeSearch: QtObject {
        signal appsChanged()
        property var catalog: ({ blockchain_ui: { name: "blockchain_ui", title: "Blockchain", icon: "",
                                                  fullBleed: false, state: "available",
                                                  repositoryUrl: "https://repo.test/" } })
        function findApps(q, max) {
            const rows = [{ name: "wallet_ui", title: "Wallet", icon: "", fullBleed: false, state: "running" },
                          { name: "walrus_ui", title: "Walrus", icon: "", fullBleed: false, state: "available",
                            repositoryUrl: "https://repo.test/" }]
            return q.toLowerCase().indexOf("wa") === 0 ? rows.slice(0, max) : []
        }
        function app(name) {
            for (const a of testCase.backend.launcherApps)
                if (a.name === name)
                    return { name: name, title: a.displayName, state: a.isLoaded ? "running" : "installed" }
            return catalog[name] || ({})
        }
    }
    property var homeStore: QtObject { property string layout: "" }
    property var activityLog: QtObject {
        property var entries: []
        function clear() {}
    }

    Component { id: pageComp; NewTabPage {} }
    SignalSpy { id: launched; signalName: "launchApp" }
    SignalSpy { id: system; signalName: "openSystemApp" }
    SignalSpy { id: installs; signalName: "installApp" }

    function init() {
        backend.launcherApps = baseApps
        backend.appWidgets = []
        backend.widgetActions = []
        homeStore.layout = ""
        launched.clear(); system.clear(); installs.clear()
    }
    function cleanup() { Theme.viewWidth = 0 }

    function makePage(w, h) {
        Theme.viewWidth = w
        const page = createTemporaryObject(pageComp, testCase, { width: w, height: h || testCase.height })
        verify(page)
        launched.target = page; system.target = page; installs.target = page
        waitForRendering(page)
        return page
    }
    // Edit home's Add widget menu entry for `id` (menu items are not the
    // page's children, so findChild cannot reach them).
    function addEntry(page, id) {
        const menu = find(page, "newTab.addMenu")
        for (let i = 0; i < menu.count; ++i)
            if (menu.itemAt(i) && menu.itemAt(i).objectName === "newTab.show." + id) return menu.itemAt(i)
        verify(false, "no Add widget entry " + id)
    }
    function find(page, name) {
        const item = findChild(page, name)
        verify(item, name)
        return item
    }
    function type(page, text) {
        page.focusSearch()
        tryVerify(() => find(page, "newTab.search").textInput.activeFocus)
        for (const c of text) keyClick(c)
    }

    function test_one_row_search_apps_and_edit_home() {
        const page = makePage(1280)
        const search = find(page, "newTab.search")
        const row = find(page, "newTab.searchRow")
        verify(row.visible)
        compare(search.placeholderText, "Search Basecamp")
        verify(!search.shortcutItem.visible, "no Ctrl+K chip: Ctrl+T and Ctrl+L are the keys")
        const edit = find(page, "newTab.edit")
        verify(edit.visible)
        // Edit home in the row, level with the search, not on a row of its own.
        const s = search.mapToItem(page, 0, 0), e = edit.mapToItem(page, 0, 0)
        verify(e.x > s.x + search.width)
        verify(Math.abs((e.y + edit.height / 2) - (s.y + search.height / 2)) < 2)
        verify(!find(page, "newTab.editBar").visible)
        // Squares as tall as the search.
        compare(edit.height, search.height)
        compare(edit.width, edit.height)
        // The icons open Basecamp's own apps.
        for (const [name, key] of [["applications", "sys:applications"], ["packages", "sys:packages"],
                                   ["settings", "sys:settings"]]) {
            const b = find(page, "newTab.bar." + name)
            verify(b.visible)
            mouseClick(b)
            compare(system.signalArguments[system.count - 1][0], key)
        }
        compare(system.count, 3)
    }

    function test_typing_opens_the_dropdown_over_the_page() {
        const page = makePage(1280)
        const grid = find(page, "newTab.widgets")
        const before = grid.mapToItem(page, 0, 0)
        type(page, "wa")
        const box = find(page, "newTab.suggestions")
        tryVerify(() => box.visible)
        // The page is not replaced and does not move.
        verify(grid.visible)
        compare(grid.mapToItem(page, 0, 0), before)
        verify(!find(page, "newTab.results").visible)
        // Apps first, then what apps published, then Show all.
        compare(page.suggestions.map(r => r.key), ["wallet_ui", "walrus_ui", "o1"])
        compare(page.suggestions[2].source, "Wallet", "who published it, as Basecamp knows the app")
        verify(find(page, "newTab.showAll").visible)
        // Over the cards: drawn above them.
        const p = box.mapToItem(page, box.width / 2, box.height - 4)
        compare(page.childAt(p.x, p.y) !== null, true)
    }

    function test_keys_move_and_enter_opens() {
        const page = makePage(1280)
        type(page, "wa")
        tryVerify(() => page.dropdownShown)
        keyClick(Qt.Key_Down)                 // Walrus
        keyClick(Qt.Key_Down)                 // the transaction
        keyClick(Qt.Key_Up)                   // back to Walrus
        keyClick(Qt.Key_Return)
        compare(installs.count, 1, "Walrus is in the catalog: Enter installs it")
        compare(installs.signalArguments[0][0], "walrus_ui")
        verify(!page.dropdownShown)
        // Enter on the first row opens the running app.
        type(page, "l")
        tryVerify(() => page.dropdownShown)
        page.clearSearch()
        type(page, "wa")
        keyClick(Qt.Key_Return)
        compare(launched.count, 1)
        compare(launched.signalArguments[0][0], "wallet_ui")
    }

    function test_esc_closes_and_keeps_the_text() {
        const page = makePage(1280)
        type(page, "wa")
        tryVerify(() => page.dropdownShown)
        keyClick(Qt.Key_Escape)
        verify(!page.dropdownShown)
        compare(find(page, "newTab.search").text, "wa")
        // Down opens it again; Esc twice clears the text.
        keyClick(Qt.Key_Down)
        verify(page.dropdownShown)
        keyClick(Qt.Key_Escape)
        keyClick(Qt.Key_Escape)
        compare(find(page, "newTab.search").text, "")
    }

    function test_a_click_outside_closes_it() {
        const page = makePage(1280)
        type(page, "wa")
        tryVerify(() => page.dropdownShown)
        mouseClick(page, page.width / 2, page.height - 10)
        verify(!page.dropdownShown)
        compare(find(page, "newTab.search").text, "wa")
        // A click on a row is the row's.
        keyClick(Qt.Key_Down)
        // Click once the row is laid out (the dropdown sizes on polish).
        tryVerify(() => find(page, "newTab.suggestion.wallet_ui").height > 0)
        waitForRendering(page)
        mouseClick(find(page, "newTab.suggestion.wallet_ui"))
        compare(launched.count, 1)
    }

    function test_show_all_opens_the_full_page() {
        const page = makePage(1280)
        type(page, "wa")
        tryVerify(() => page.dropdownShown)
        // Click once the row is laid out (the dropdown sizes on polish).
        tryVerify(() => find(page, "newTab.showAll").height > 0)
        waitForRendering(page)
        mouseClick(find(page, "newTab.showAll"))
        verify(page.showAll)
        verify(!page.dropdownShown)
        verify(find(page, "newTab.results").visible)
        verify(!find(page, "newTab.widgets").visible)
        verify(find(page, "newTab.pills").visible)
        verify(find(page, "newTab.search").textInput.activeFocus)
        // Esc goes back to home, the text kept; Enter on Show all's row too.
        keyClick(Qt.Key_Escape)
        verify(!page.showAll)
        verify(find(page, "newTab.widgets").visible)
        compare(find(page, "newTab.search").text, "wa")
        keyClick(Qt.Key_Down)
        for (let i = 0; i < 5; ++i) keyClick(Qt.Key_Down)   // stops on Show all
        keyClick(Qt.Key_Return)
        verify(page.showAll)
        // The text gone, the full page goes.
        page.clearSearch()
        verify(!page.showAll)
    }

    function test_focus_search_is_what_ctrl_t_and_ctrl_l_call() {
        const page = makePage(1280)
        find(page, "newTab.edit").forceActiveFocus()
        page.focusSearch()
        verify(find(page, "newTab.search").textInput.activeFocus)
    }

    function test_medium_width_caps_the_dropdown_to_the_window() {
        const page = makePage(700, 300)
        verify(find(page, "newTab.searchRow").visible)
        type(page, "wa")
        const box = find(page, "newTab.suggestions")
        tryVerify(() => box.visible)
        const bottom = box.mapToItem(page, 0, box.height).y
        verify(bottom <= page.height, "dropdown bottom " + bottom + " in a window " + page.height + " tall")
    }

    function test_phone_keeps_its_full_page_results() {
        const page = makePage(390, 844)
        page.searchInBar = true
        verify(!find(page, "newTab.searchRow").visible)
        verify(find(page, "newTab.edit.phone").visible)
        page.barQuery = "wa"
        verify(find(page, "newTab.results").visible)
        verify(!page.dropdownShown)
        compare(page.suggestions, [])
        verify(!find(page, "newTab.widgets").visible)
        page.openFirst()
        compare(launched.count, 1, "the first result: what the app published opens its app")
    }

    function test_welcome_is_at_the_top_of_a_fresh_home() {
        const page = makePage(1280)
        const welcome = find(page, "newTab.widget.welcome")
        compare(welcome.y, 0)
        compare(welcome.x, 0)
        compare(welcome.width, find(page, "newTab.widgets").width)
        for (const id of ["recent", "activity", "apps"])
            verify(find(page, "newTab.widget." + id).y > welcome.y + welcome.height - 1, id + " below Welcome")
    }

    function test_welcome_says_open_or_install_from_real_state() {
        const asked = backend.catalogRequests
        const page = makePage(1280)
        compare(backend.catalogRequests, asked + 1, "Welcome asks for the catalog once")
        const node = find(page, "newTab.welcome.button.node")
        const chat = find(page, "newTab.welcome.button.chat")
        const apps = find(page, "newTab.welcome.button.apps")
        compare(chat.text, "Open Chat")
        compare(node.text, "Install Blockchain")
        compare(apps.text, "Open Applications")
        mouseClick(node)
        compare(installs.count, 1)
        compare(installs.signalArguments[0][0], "blockchain_ui")
        compare(installs.signalArguments[0][1], "https://repo.test/")
        mouseClick(chat)
        compare(launched.signalArguments[0][0], "chat_ui")
        mouseClick(apps)
        compare(system.signalArguments[0][0], "sys:applications")
        // Neither installed nor in the catalog: never Open, and no button to
        // press. (The steps are a new list on each change: find the button again.)
        const nodeButton = () => find(page, "newTab.welcome.button.node")
        const had = homeSearch.catalog
        homeSearch.catalog = ({})
        homeSearch.appsChanged()
        verify(!nodeButton().enabled)
        compare(nodeButton().text, "Blockchain: Not available")
        // Still asking the catalog: neither Install nor "Not available" yet.
        backend.appsLoading = true
        verify(!nodeButton().enabled)
        compare(nodeButton().text, "Blockchain")
        backend.appsLoading = false
        homeSearch.catalog = had
        homeSearch.appsChanged()
        compare(nodeButton().text, "Install Blockchain")
    }

    function test_hidden_welcome_stays_hidden_and_edit_home_restores_it() {
        let page = makePage(1280)
        mouseClick(find(page, "newTab.welcome.close"))
        verify(!findChild(page, "newTab.widget.welcome"))
        verify(JSON.parse(homeStore.layout).hidden.indexOf("welcome") >= 0)
        // A restart: a new page over the same saved settings.
        page.visible = false
        page = makePage(1280)
        verify(!findChild(page, "newTab.widget.welcome"))
        mouseClick(find(page, "newTab.edit"))
        verify(page.editing)
        const add = find(page, "newTab.addWidget")
        verify(add.visible)
        waitForRendering(page)          // the edit bar's Flow has placed it
        mouseClick(add)
        const chip = addEntry(page, "welcome")
        tryVerify(() => chip.visible)
        mouseClick(chip)
        tryVerify(() => JSON.parse(homeStore.layout).hidden.indexOf("welcome") < 0, 2000, "shown again")
        mouseClick(find(page, "newTab.edit"))
        tryVerify(() => findChild(page, "newTab.widget.welcome") !== null)
        const welcome = find(page, "newTab.widget.welcome")
        compare(welcome.y, 0)
    }

    function test_recent_is_one_line_and_all_apps_show_without_scrolling() {
        const page = makePage(1280)
        const row = find(page, "newTab.recent")
        verify(row.children.length > 1)
        const widget = find(page, "newTab.widget.recent")
        const bottom = row.mapToItem(widget, 0, row.height).y + page.cardPaddingV("recent")
        verify(bottom <= widget.height, "recent fits its card")
        verify(widget.height - bottom < page.pitchY, "and is no more than a step taller")
        const grid = find(page, "newTab.grid")
        const apps = find(page, "newTab.widget.apps")
        verify(grid.mapToItem(apps, 0, grid.height).y <= apps.height, "every app inside the card")
        verify(find(page, "newTab.manageRepositories").visible)
        // Home's scroll bar is on the window's edge, not the column's.
        const bar = find(page, "newTab.scrollBar")
        compare(bar.x + bar.width, page.width)
    }

    function test_widgets_fit_their_content_and_old_saves_keep_their_size() {
        // Version 2 (whole rows): Logos Nodes and Mining two rows each.
        homeStore.layout = JSON.stringify({ version: 2, hidden: ["welcome", "activity"], added: ["mining"],
            layouts: { "3": { columns: 3, blocks: [{ id: "nodes", x: 0, y: 0, w: 1, h: 2 },
                                                   { id: "mining", x: 1, y: 0, w: 1, h: 2 }] } } })
        const page = makePage(1280)
        const twoRows = 2 * (140 + page.gap) - page.gap
        compare(find(page, "newTab.widget.nodes").height, twoRows, "the size it had")
        compare(find(page, "newTab.widget.mining").height, twoRows)
        // Shrunk with Shift+Up until it stops: as tall as its content, no less.
        page.editing = true
        // Each press lays the grid out again: the card is a new one each time.
        for (let i = 0; i < 12; ++i) {
            find(page, "newTab.widget.mining").forceActiveFocus()
            keyClick(Qt.Key_Up, Qt.ShiftModifier)
        }
        tryVerify(() => find(page, "newTab.widget.mining").height < twoRows, 2000, "shrunk")
        const fitted = find(page, "newTab.widget.mining")
        const need = find(page, "newTab.mining").implicitHeight + 2 * page.cardPaddingV("mining")
        verify(fitted.height >= need, fitted.height + " holds " + need)
        verify(fitted.height - need < page.pitchY, "and is no more than a step taller")
        page.editing = false
    }

    function test_edit_home_adds_an_activity_widget_per_tag() {
        const page = makePage(1280)
        page.editing = true
        const add = find(page, "newTab.addWidget")
        verify(add.visible)
        waitForRendering(page)
        mouseClick(add)
        const item = addEntry(page, "activity:important")
        compare(item.text, "Activity: Important")
        tryVerify(() => item.visible)
        mouseClick(item)
        tryVerify(() => homeStore.layout.indexOf("activity:important") >= 0, 2000, "saved: " + homeStore.layout)
        tryVerify(() => findChild(page, "newTab.widget.activity:important") !== null, 2000,
                  "shown: " + JSON.stringify(page.shownWidgets) + " " + JSON.stringify(page.layout.blocks.map(b => b.id)))
        // Removed again from its plate's ✕, as a hidden widget would be.
        page.hideWidget("activity:important")
        tryVerify(() => findChild(page, "newTab.widget.activity:important") === null)
    }

    function test_welcome_tiles_line_up_side_by_side() {
        // A one-line and a two-line description put the buttons at the same height.
        const page = makePage(1100)
        const card = find(page, "newTab.welcome")
        const ids = ["node", "chat", "storage", "apps"]
        const y = id => find(page, "newTab.welcome.button." + id).mapToItem(card, 0, 0).y
        for (let i = 1; i < ids.length; ++i)
            compare(y(ids[i]), y(ids[0]), ids[i] + " button level with " + ids[0])
    }

    function test_welcome_stacks_with_full_width_targets_on_a_phone() {
        const page = makePage(390, 844)
        page.searchInBar = true
        const card = find(page, "newTab.welcome")
        const node = find(page, "newTab.welcome.button.node")
        const chat = find(page, "newTab.welcome.button.chat")
        verify(chat.mapToItem(card, 0, 0).y > node.mapToItem(card, 0, 0).y, "stacked")
        // Full width of its tile (less the tile's padding).
        compare(node.width, find(page, "newTab.welcome.step.node").width - Theme.spacing.large * 2)
        verify(node.height >= Theme.size.touchTarget, "button " + node.height)
        const close = find(page, "newTab.welcome.close")
        verify(close.width >= Theme.size.touchTarget && close.height >= Theme.size.touchTarget)
        // All of it fits its card.
        const last = find(page, "newTab.welcome.button.apps")
        const widget = find(page, "newTab.widget.welcome")
        verify(last.mapToItem(widget, 0, last.height).y <= widget.height,
               "last button ends at " + last.mapToItem(widget, 0, last.height).y + " of " + widget.height)
    }

    // ── Home widgets apps provide (docs/custom-shell/WIDGETS.md) ─────────
    readonly property string npKey: "widget:receiver_ui:now-playing"
    readonly property var nowPlaying: ({ app: "receiver_ui", id: "now-playing", title: "Now playing",
                                         description: "The station you're listening to, with Play and Stop.",
                                         size: "third", live: false, busy: "", failed: "" })
    function withReceiver(widgets) {
        backend.launcherApps = baseApps.concat([{ name: "receiver_ui", displayName: "Receiver", iconPath: "",
                                                  isLoaded: true }])
        backend.appWidgets = widgets || [nowPlaying]
    }
    function live(state, extra) {
        return Object.assign({}, nowPlaying, { live: true, updated: Date.now(), state: state }, extra || {})
    }
    readonly property var stopped: ({ status: { text: "Stopped", tone: "neutral" }, headline: "Not playing",
                                      detail: "6 stations live",
                                      rows: [{ title: "Lo-fi Lagoon", subtitle: "Live" }],
                                      actions: [{ id: "play", label: "Play" }] })
    function cardPage(width, widgets) {
        withReceiver(widgets)
        homeStore.layout = JSON.stringify({ version: 3, hidden: ["welcome"], layouts: {}, added: [npKey] })
        return makePage(width || 1280)
    }
    // The card, once the grid made it as tall as its content (noteNeeds, a frame later).
    function appCard(page) {
        tryVerify(() => findChild(page, "newTab.appWidget." + npKey) !== null, 2000, "the card")
        // Each layout change makes new cards: look them up each time.
        tryVerify(() => {
            const widget = findChild(page, "newTab.widget." + npKey)
            const content = findChild(page, "newTab.appWidget." + npKey)
            return widget && content && content.mapToItem(widget, 0, content.implicitHeight).y <= widget.height
        }, 2000, "the card holds its content")
        return find(page, "newTab.appWidget." + npKey)
    }
    function menuEntry(menu, name) {
        for (let i = 0; i < menu.count; ++i)
            if (menu.itemAt(i) && menu.itemAt(i).objectName === name) return menu.itemAt(i)
        verify(false, "no menu entry " + name)
    }

    function test_add_widget_lists_each_installed_apps_widgets_after_basecamps_own() {
        withReceiver()
        const page = makePage(1280)
        page.editing = true
        const add = find(page, "newTab.addWidget")
        waitForRendering(page)
        mouseClick(add)
        const item = addEntry(page, npKey)
        compare(item.text, "Now playing · Receiver")
        const menu = find(page, "newTab.addMenu")
        let own = -1, app = -1
        for (let i = 0; i < menu.count; ++i) {
            const name = menu.itemAt(i) ? menu.itemAt(i).objectName : ""
            if (name === "newTab.show.activity:important") own = i
            if (name === "newTab.show." + npKey) app = i
        }
        verify(own >= 0 && own < app, "Basecamp's own first: " + own + " < " + app)
        tryVerify(() => item.visible)
        mouseClick(item)
        tryVerify(() => homeStore.layout.indexOf(npKey) >= 0, 2000, "saved: " + homeStore.layout)
        page.editing = false
        appCard(page)
        // Once on home it is not offered again.
        compare(page.addableWidgets.indexOf(npKey), -1)
    }

    function test_a_card_with_no_state_says_open_the_app() {
        const page = cardPage()
        const card = appCard(page)
        const placeholder = find(card, "appWidget.placeholder")
        verify(placeholder.visible)
        compare(placeholder.text, "Open Receiver to see this")
        verify(!find(card, "appWidget.headline").visible, "no old state passed off as current")
        compare(find(card, "appWidget.title").text, "Now playing")
        compare(find(card, "appWidget.app").text, "Receiver")
        mouseClick(find(card, "appWidget.open"))
        compare(launched.count, 1)
        compare(launched.signalArguments[0][0], "receiver_ui")
    }

    function test_a_live_card_draws_the_glance_and_its_buttons_go_to_the_app() {
        const page = cardPage(1280, [live(stopped)])
        const card = appCard(page)
        verify(!find(card, "appWidget.placeholder").visible)
        compare(find(card, "appWidget.status").text, "Stopped")
        compare(find(card, "appWidget.headline").text, "Not playing")
        compare(find(card, "appWidget.detail").text, "6 stations live")
        compare(find(card, "appWidget.row.0.title").text, "Lo-fi Lagoon")
        compare(find(card, "appWidget.row.0.subtitle").text, "Live")
        const play = find(card, "appWidget.action.play")
        compare(play.text, "Play")
        mouseClick(play)
        compare(backend.widgetActions, [["receiver_ui", "now-playing", "play"]])
        compare(launched.count, 0, "a button is not the card")
        // The state follows the host's.
        backend.appWidgets = [live({ status: { text: "Live", tone: "good" }, headline: "Lo-fi Lagoon",
                                     detail: "Buffer 8 s", actions: [{ id: "stop", label: "Stop" }] })]
        tryCompare(find(card, "appWidget.headline"), "text", "Lo-fi Lagoon")
        compare(find(card, "appWidget.status").text, "Live")
        verify(!findChild(card, "appWidget.action.play"))
        verify(find(card, "appWidget.action.stop").visible)
    }

    function test_a_busy_button_waits_and_a_failed_one_says_so() {
        const page = cardPage(1280, [live(stopped, { busy: "play" })])
        const card = appCard(page)
        verify(!find(card, "appWidget.action.play").enabled, "busy until the app answers")
        verify(find(card, "appWidget.busy").visible)
        mouseClick(find(card, "appWidget.action.play"))
        compare(backend.widgetActions.length, 0)
        backend.appWidgets = [live(stopped, { failed: "Play" })]
        tryCompare(find(card, "appWidget.failed"), "visible", true)
        compare(find(card, "appWidget.failed").text, "Couldn't Play")
        verify(find(card, "appWidget.action.play").enabled)
        verify(!find(card, "appWidget.busy").visible)
    }

    function test_tapping_the_card_opens_the_app() {
        const page = cardPage(1280, [live(stopped)])
        const card = appCard(page)
        mouseClick(find(card, "appWidget.headline"))
        compare(launched.count, 1)
        compare(launched.signalArguments[0][0], "receiver_ui")
    }

    function test_the_cards_menu_opens_or_removes_it() {
        const page = cardPage(1280, [live(stopped)])
        const card = appCard(page)
        mouseClick(find(card, "appWidget.more"))
        const menu = find(card, "appWidget.menu")
        tryVerify(() => menu.opened)
        compare(menuEntry(menu, "appWidget.menu.open").text, "Open Receiver")
        mouseClick(menuEntry(menu, "appWidget.menu.remove"))
        tryVerify(() => homeStore.layout.indexOf(npKey) < 0, 2000, "removed: " + homeStore.layout)
        tryVerify(() => findChild(page, "newTab.appWidget." + npKey) === null)
    }

    function test_a_widget_no_longer_declared_has_no_card() {
        const page = cardPage()
        appCard(page)
        backend.appWidgets = []   // uninstalled, or no longer declared
        tryVerify(() => findChild(page, "newTab.widget." + npKey) === null, 2000, "its card goes")
    }

    function test_a_card_fits_a_phone() {
        const page = cardPage(390, [live(stopped)])
        page.searchInBar = true
        const card = appCard(page)
        const widget = find(page, "newTab.widget." + npKey)
        const play = find(card, "appWidget.action.play")
        verify(play.mapToItem(widget, 0, play.height).y <= widget.height, "button inside its card")
        verify(widget.x + widget.width <= page.width)
        verify(find(card, "appWidget.more").width >= Theme.size.touchTarget)
    }

    // An app's new state redraws its card, never home's grid: an app updating
    // every second must not rebuild every card (or close a menu that is open).
    function test_a_new_state_keeps_the_cards() {
        const page = cardPage(1280, [live(stopped)])
        const card = appCard(page)
        const apps = find(page, "newTab.widget.apps")
        backend.appWidgets = [live(Object.assign({}, stopped, { headline: "Lo-fi Lagoon" }))]
        tryCompare(find(card, "appWidget.headline"), "text", "Lo-fi Lagoon")
        verify(findChild(page, "newTab.appWidget." + npKey) === card, "the same card")
        verify(findChild(page, "newTab.widget.apps") === apps, "the same grid")
    }
}
