import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons
import Basecamp.Icons
import Basecamp.Installer

import "SearchHighlight.js" as Highlight
import "HomeGrid.js" as HomeGrid
import "Feed.js" as Feed

// Basecamp's home (the "Basecamp" tab): search, and under it a grid of
// widgets: Welcome, Recent apps, Activity and All apps (see Widgets below). Activity
// is the panel's two tiers, compact: what is important (pinned notifications),
// then the feed of what apps published, read notifications and Basecamp's own
// events, newest first (docs/experiments/NOTIFICATIONS.md, OBJECTS.md "Feed").
// Applications, Package Manager and Settings are listed like any app.
// Picking a tile asks the shell to turn the current home tab into that app.
// At phone width (searchInBar, set by the shell) the one bar at the bottom is
// the search (barQuery) and the grid has one column.
//
// The search is an address bar (docs/experiments/OBJECTS.md "Search"). Wider
// than a phone it sits in one row with Applications, Package Manager,
// Settings and Edit home, and typing opens a dropdown under it, over the
// page, which stays as it is (SearchSuggestions): the apps that match first
// (basecamp-experiments#32: installed ones Running or with Open, the
// catalog's with Install, from `homeSearch`, src/HomeSearch; the match
// marked, #46), then a few things apps published, then "Show all results",
// the full results page with type pills and related apps. Up and Down move
// along the dropdown, Enter opens, Esc closes it and keeps the text, a click
// outside closes it. On the full page Down moves into the rows, Up and Down
// along them, Enter opens one, Up from the first or Esc goes back to the
// search, and typing on a row types in the search (#48). At phone width the
// search is the one bar's and its results are the full page, as before.
Rectangle {
    id: root

    signal openSystemApp(string key)
    signal launchApp(string name)
    // An app from the catalog: its install dialog.
    signal installApp(string name, string repositoryUrl)

    function focusSearch() { search.forceActiveFocus() }
    function clearSearch() { search.text = "" }
    // Esc on home: a focused row goes back to the search, the dropdown
    // closes (the text stays), a pill clears, the full page goes, then the
    // text goes. True when it did something.
    function escapeSearch() {
        if (root.editing) { root.editing = false; root.focusSearch(); return true }
        if (d.rowFocused()) { root.focusSearch(); return true }
        if (root.dropdownShown) { d.dropdownOpen = false; return true }
        if (root.pill !== "") { root.pill = ""; return true }
        if (root.showAll) { root.showAll = false; return true }
        if (!root.searchInBar && search.text.length > 0) { search.text = ""; return true }
        return false
    }

    property bool searchInBar: false
    property string barQuery: ""
    readonly property string typed: searchInBar ? barQuery : search.text
    readonly property string query: typed.trim().toLowerCase()
    readonly property int tileSize: 64
    readonly property int pitch: 112

    // The shell's own apps, as tiles beside the installed ones.
    // A square on the search row, as tall as the search: grey, a little
    // lighter under the pointer, the icon white then (or while `lit`).
    component BarButton: Rectangle {
        id: bb
        property alias iconSource: bbGlyph.source
        property string label: ""
        property bool lit: false
        signal clicked()
        implicitWidth: search.height
        implicitHeight: search.height
        radius: Theme.spacing.radiusMedium
        // Raised at rest, sinks on hover (the other way round read as disabled).
        color: bbIcon.isActive || bb.lit ? Theme.palette.backgroundButton : Theme.palette.backgroundMuted
        LogosIconButton {
            id: bbIcon
            anchors.fill: parent
            flat: true
            Accessible.name: bb.label
            onClicked: bb.clicked()
        }
        // The glyph is drawn here: tinting Basecamp's grey icons
        // darkens them, so at rest it is the asset's own grey (the ✕'s),
        // brightened to white on hover.
        LogosIcon {
            id: bbGlyph
            anchors.centerIn: parent
            width: bbIcon.iconSize
            height: bbIcon.iconSize
            color: Theme.palette.text
            brightness: bbIcon.isActive || bb.lit ? 1.0 : 0
        }
        LogosToolTip {
            text: bb.label
            placement: LogosToolTip.Bottom
            visible: bbIcon.hovered
        }
    }

    readonly property var systemApps: [
        { key: "sys:applications", label: qsTr("Applications"),    glyph: BasecampIcons.dashboard },
        { key: "sys:packages",     label: qsTr("Package Manager"), glyph: BasecampIcons.modules },
        { key: "sys:settings",     label: qsTr("Settings"),        glyph: BasecampIcons.settings }
    ]
    // An installed app as a tile: { key, label, artwork, fullBleed }.
    function appTile(a) {
        return { key: a.name, label: a.displayName || a.name, artwork: a.iconPath || "",
                 fullBleed: a.supportsFullBleedIcon === true }
    }
    function open(app) {
        if (app.key.startsWith("sys:"))
            root.openSystemApp(app.key)
        else
            root.launchApp(app.key)
    }
    readonly property var apps: {
        const list = (backend.launcherApps || []).slice()
        list.sort((a, b) => (a.displayName || a.name).localeCompare(b.displayName || b.name))
        return list
    }

    // Every app: installed ones, then the shell's. Typing does not change
    // it (the dropdown is over the page).
    readonly property var shownApps: apps.map(appTile).concat(systemApps)

    function openFirst() {
        if (root.query.length > 0) {
            const list = root.fullPage ? root.results : root.suggestions
            if (list.length > 0) root.activate(list[0])
            return
        }
        if (shownApps.length > 0)
            root.open(shownApps[0])
    }

    // ── Results (#32) ───────────────────────────────────────────────────
    // Bumped when the host's apps change, so `results` reads them again.
    property int appsRevision: 0
    Connections {
        target: typeof homeSearch !== "undefined" ? homeSearch : null
        function onAppsChanged() { root.appsRevision++ }
    }
    // Every word starts a word of `label`.
    function wordMatch(label, q) {
        const words = Highlight.tokens(label)
        return Highlight.tokens(q).every(t => words.some(w => w.indexOf(t) === 0))
    }
    // ── Typed results (shell objects, docs/experiments/OBJECTS.md) ──────
    // What apps published for search (basecamp.objects.publish), ranked by
    // the host (backend.searchObjects). A type pill narrows them to one type
    // and lists the apps that have that type (#36); Esc or the pill again
    // clears it.
    property string pill: ""
    readonly property var objectCounts: {
        backend.objectsRevision
        return root.fullPage && backend.objectCounts ? backend.objectCounts(root.typed) : ({})
    }
    readonly property var pills: objectCounts.types || []
    function typeLabel(type) {
        const names = { account: qsTr("Accounts"), asset: qsTr("Assets"), transaction: qsTr("Transactions"),
                        message: qsTr("Messages"), post: qsTr("Posts"), community: qsTr("Communities"),
                        contact: qsTr("Contacts"), news: qsTr("News"), notification: qsTr("Notifications") }
        if (names[type]) return names[type]
        // An app's own type, x.<app>.<name>: its name.
        const parts = String(type).split(".")
        return parts[parts.length - 1]
    }
    // What an app published as a result row: its app's tile and the app's
    // name as Basecamp knows it (Feed.sourceOf), never one the object gives.
    function objectRow(o) {
        return { key: o.id, title: o.title || "", subtitle: o.subtitle || "",
                 icon: o.icon || "", fullBleed: o.iconFullBleed === true, glyph: "",
                 state: "object", repositoryUrl: "", section: "objects",
                 app: o.app, type: o.type, typeName: root.typeLabel(o.type),
                 source: Feed.sourceOf(o.app, root.apps).label }
    }
    // The apps that match: installed and catalog ones, then Basecamp's own.
    function appRows(max) {
        const out = []
        const found = typeof homeSearch !== "undefined" && homeSearch
            ? homeSearch.findApps(root.typed, max) : []
        for (const a of found)
            out.push({ key: a.name, title: a.title, subtitle: "", icon: a.icon, fullBleed: a.fullBleed,
                       glyph: "", state: a.state, repositoryUrl: a.repositoryUrl || "", section: "apps",
                       app: a.name, type: "" })
        for (const sys of root.systemApps)
            if (root.wordMatch(sys.label, root.typed))
                out.push({ key: sys.key, title: sys.label, subtitle: "", icon: "", fullBleed: false,
                           glyph: sys.glyph, state: "installed", repositoryUrl: "", section: "apps",
                           app: "", type: "" })
        return out
    }
    function appRow(name, section) {
        for (const a of root.apps)
            if (a.name === name)
                return { key: a.name, title: a.displayName || a.name, subtitle: "", icon: a.iconPath || "",
                         fullBleed: a.supportsFullBleedIcon === true, glyph: "",
                         state: (backend.loadingModules || []).indexOf(a.name) >= 0 || a.isLoaded ? "running" : "installed",
                         repositoryUrl: "", section: section, app: a.name, type: "" }
        return null
    }

    // The full results page (Show all; a phone's search): { key, title,
    // subtitle, icon, fullBleed, glyph, state, repositoryUrl, section, app,
    // type, typeName, source }, in sections: what apps published
    // ("objects"), then apps that match ("apps"), or with a pill the apps
    // with that type ("related"). `state` is running / installed / available,
    // or "object".
    readonly property var results: {
        root.appsRevision
        backend.objectsRevision
        if (!root.fullPage) return []
        const objects = backend.searchObjects
            ? backend.searchObjects(root.typed, root.pill ? { types: [root.pill] } : {}, root.pill ? 30 : 6) : []
        const out = objects.map(root.objectRow)
        if (root.pill) {
            for (const r of (backend.appsWithType ? backend.appsWithType(root.pill) : [])) {
                const row = root.appRow(r.app, "related")
                if (row) out.push(row)
            }
            return out
        }
        return out.concat(root.appRows(8))
    }
    // The dropdown: at most kSuggestions rows, apps first (at most five),
    // then what apps published.
    readonly property int kSuggestions: 8
    readonly property var suggestions: {
        root.appsRevision
        backend.objectsRevision
        if (root.query.length === 0 || root.searchInBar || root.showAll) return []
        const apps = root.appRows(5).slice(0, 5)
        const objects = backend.searchObjects
            ? backend.searchObjects(root.typed, {}, root.kSuggestions - apps.length) : []
        return apps.concat(objects.map(root.objectRow)).slice(0, root.kSuggestions)
    }
    function sectionTitle(section) {
        return section === "objects" ? (root.pill ? root.typeLabel(root.pill) : qsTr("In your apps"))
             : section === "related" ? qsTr("Apps with %1").arg(root.typeLabel(root.pill).toLowerCase())
             : qsTr("Apps")
    }
    function activate(r) {
        d.dropdownOpen = false
        if (r.state === "object")
            root.launchApp(r.app)          // its app; the object itself needs a host hook (OBJECTS.md)
        else if (r.state === "available")
            root.installApp(r.key, r.repositoryUrl)
        else
            root.open({ key: r.key })
    }

    // Show all: the full results page for what is typed, until the text goes
    // or Esc. A phone's search is always the full page.
    property bool showAll: false
    readonly property bool fullPage: query.length > 0 && (searchInBar || showAll)
    readonly property bool dropdownShown: d.dropdownOpen && !searchInBar && !showAll && query.length > 0
    onQueryChanged: {
        if (query.length === 0) { pill = ""; showAll = false; d.dropdownOpen = false }
        else root.askCatalog()
    }
    // The catalog is fetched the first time something needs it (as upstream's
    // welcome page does): a search, or Welcome's Install buttons.
    property bool catalogAsked: false
    function askCatalog() {
        if (root.catalogAsked || !backend.requestCatalog) return
        root.catalogAsked = true
        backend.requestCatalog()
    }
    function openShowAll() {
        d.dropdownOpen = false
        root.showAll = true
        root.focusSearch()
    }

    QtObject {
        id: d
        // The dropdown: open while typing, `current` its highlighted row
        // (suggestions.length is "Show all").
        property bool dropdownOpen: false
        property int current: 0
        function moveCurrent(step) {
            const last = root.suggestions.length > 0 ? root.suggestions.length : 0
            d.current = Math.max(0, Math.min(last, d.current + step))
        }
        function enterCurrent() {
            if (d.current >= root.suggestions.length) {
                if (root.suggestions.length > 0) root.openShowAll()
            } else {
                root.activate(root.suggestions[d.current])
            }
        }
        function rowFocused() {
            const w = root.Window.window
            const f = w ? w.activeFocusItem : null
            for (let it = f; it; it = it.parent)
                if (it === resultsColumn) return true
            return false
        }
        function focusRow(i) {
            const item = resultsRepeater.itemAt(i)
            const row = item ? item.row : null
            if (!row) return false
            row.forceActiveFocus(Qt.TabFocusReason)
            // Keep it in view.
            const y = row.mapToItem(body, 0, 0).y
            if (y < scroller.contentY) scroller.contentY = y
            else if (y + row.height > scroller.contentY + scroller.height)
                scroller.contentY = y + row.height - scroller.height
            return true
        }
    }

    color: Theme.palette.background

    // The search keeps focus, and Qt's own cursor blinks forever: each blink
    // redraws the whole New tab, so an idle window never stops drawing
    // (~5% CPU in software rendering, basecamp-theming#20). This cursor
    // blinks for a few seconds after the last edit, then stays solid. A
    // cursor delegate also stops TextInput's built-in blink timer.
    Component {
        id: calmCursor
        Rectangle {
            id: caret
            property bool blinking: true
            readonly property Item input: parent
            width: Theme.size.borderWidth
            color: input ? input.color : Theme.palette.text
            visible: input ? input.cursorVisible : false
            onVisibleChanged: { blinking = true; calm.restart() }
            Component.onCompleted: calm.start()

            SequentialAnimation {
                running: caret.visible && caret.blinking
                loops: Animation.Infinite
                alwaysRunToEnd: true            // stop on the visible half
                PauseAnimation { duration: 600 }
                PropertyAction { target: caret; property: "opacity"; value: 0 }
                PauseAnimation { duration: 600 }
                PropertyAction { target: caret; property: "opacity"; value: 1 }
            }
            Timer { id: calm; interval: 10000; onTriggered: caret.blinking = false }
            Connections {
                target: caret.input
                function onTextChanged() { caret.blinking = true; calm.restart() }
                function onCursorPositionChanged() { caret.blinking = true; calm.restart() }
            }
        }
    }
    Component.onCompleted: {
        search.textInput.cursorDelegate = calmCursor
        if (root.nodeStatus) root.nodeStatus.active = root.nodesShown
    }

    readonly property var activity: typeof activityLog !== "undefined" && activityLog ? activityLog.entries : []

    // ── Widgets (basecamp-experiments#49-#54) ───────────────────────────
    // Home under the search is a grid of widgets (HomeGrid.js): as many
    // columns as the width takes, heights in quarter rows. Edit home moves a card
    // (drag it, or arrow keys), resizes it (its corner, or Shift and arrows)
    // and hides it (its x, or Delete); Done or Esc ends it. Home keeps one
    // layout per column count (homeStore, src/HomeLayoutStore). A widget
    // with nothing to show says what will show up there.
    property bool editing: false
    readonly property int gap: Theme.spacing.medium
    // One step of a card's height (HomeGrid.kRowSteps a row), with the gap.
    readonly property real pitchY: HomeGrid.stepPitch(gap)
    readonly property real pitchX: gridArea.columnWidth + gap
    readonly property int columns: HomeGrid.columnsFor(gridArea.width)
    readonly property var saved: HomeGrid.fromSettings(HomeGrid.parse(
        typeof homeStore !== "undefined" && homeStore ? homeStore.layout : ""))
    readonly property var hiddenWidgets: saved.hidden
    // Home widgets installed apps declare (docs/custom-shell/WIDGETS.md), by
    // their HomeGrid id, with what each last showed (the host's WidgetStore).
    // Setting their sizes in HomeGrid before `layout` reads them.
    readonly property var appWidgets: {
        const byId = {}, sizes = {}
        for (const w of (backend.appWidgets || [])) {
            const id = HomeGrid.appWidgetId(w.app, w.id)
            byId[id] = w
            sizes[id] = w.size
        }
        HomeGrid.setAppWidgetSizes(sizes)
        return byId
    }
    // Home's widgets: the four unless hidden, then those added; an app's
    // only while it is installed and still declares it.
    readonly property var shownWidgets:
        HomeGrid.widgetIds().filter(id => saved.hidden.indexOf(id) < 0)
            .concat(saved.added.filter(id => !HomeGrid.isAppWidget(id) || root.appWidgets[id] !== undefined))
    readonly property var layout: (root.appWidgets, HomeGrid.layoutFor(saved.layouts, columns, root.shownWidgets,
                                                                      root.fitRows, root.needRows))
    // What Edit home's Add widget offers: the hidden ones, then Activity for
    // each tag the feed has (Important and Basecamp first), then every
    // installed app's widgets, the ones not on home yet.
    readonly property var addableWidgets: {
        const tags = ["important"].concat(Feed.pills(Feed.merge(root.feed.rows, root.hostRows)).map(p => p.id))
        if (tags.indexOf("basecamp") < 0) tags.splice(1, 0, "basecamp")
        return root.hiddenWidgets.concat(HomeGrid.optionalWidgetIds(), tags.map(t => HomeGrid.kTagPrefix + t),
                                         Object.keys(root.appWidgets))
            .filter(id => root.saved.added.indexOf(id) < 0)
    }
    // One pass, unlike chained arg(): an app's title that reads "%2" stays as it is.
    function fill(template, values) {
        return template.replace(/%([1-9])/g, (match, n) => n <= values.length ? values[n - 1] : match)
    }
    // An installed app as home knows it: its row of launcherApps, or its name.
    function installedApp(name) {
        return root.apps.find(a => a.name === name) || { name: name, displayName: name }
    }

    // Rows a widget's content needs at `w` columns (HomeGrid.layoutFor):
    // Recent apps one line of tiles, All apps every app; 0 for the others.
    function fitRows(id, w) {
        if (id !== "recent" && id !== "apps") return 0
        const inner = w * root.pitchX - root.gap - root.cardPadding(id) * 2
        const perLine = root.perLine(inner)
        const lines = id === "recent" ? 1 : Math.max(1, Math.ceil(root.shownApps.length / perLine))
        const content = labelMeasure.implicitHeight + root.labelGap(id)
            + lines * root.tileHeight(id) + root.cardPaddingV(id) * 2
        return Math.max(1, Math.ceil((content + root.gap) / root.pitchY))
    }
    // Steps each card's content needs (HomeGrid.layoutFor's needRows), as it
    // was last drawn: a card is never shorter, so nothing is cut. A card
    // notes its height in `drawnNeeds`; noteNeeds takes them in once the
    // grid has settled, so the layout never changes under a card mid-draw.
    property var contentRows: ({})
    property var drawnNeeds: ({})
    function needRows(id) { return root.contentRows[id] || 0 }
    function noteNeed(id, px) {
        root.drawnNeeds[id] = Math.ceil((px + root.gap) / root.pitchY)
        Qt.callLater(root.noteNeeds)
    }
    function noteNeeds() {
        const next = Object.assign({}, root.contentRows, root.drawnNeeds)
        root.drawnNeeds = {}
        if (Object.keys(next).some(id => next[id] !== root.contentRows[id])) root.contentRows = next
    }
    // Recent apps sits in one row: a tighter card and tiles.
    function cardPadding(id) { return Theme.spacing.medium }
    // Recent apps' card is one row: less room above and below than the sides.
    function cardPaddingV(id) { return id === "recent" ? Theme.spacing.small : Theme.spacing.medium }
    // A tile as All apps draws it; in Recent apps' one row without the room
    // under the name.
    function tileHeight(id) { return id === "recent" ? root.tileSize + 36 : root.tileSize + 48 }
    function labelGap(id) { return Theme.spacing.tiny }
    // Tiles across `inner` px: as many as fit at minPitch, spread to fill it.
    readonly property int minPitch: 108
    function perLine(inner) { return Math.max(1, Math.floor(inner / root.minPitch)) }
    SectionLabel { id: labelMeasure; visible: false; text: "Ag" }
    readonly property var notificationCenter: backend.notifications || null
    readonly property var notificationItems: notificationCenter ? notificationCenter.items : []

    // ── Activity (SHELL-OBJECTS-SPEC §7, NOTIFICATIONS.md) ──────────────
    // The feed: what apps published and the notifications already read,
    // newest first, at most 200 (the host's cap; `total` is how many there
    // were), with Basecamp's own events merged in. Above it what is important.
    // Rows new on this visit keep a dot (feedNew) after home marks them seen;
    // a visit ends when home is left (`looking`, set by the shell).
    property bool looking: true
    property var feedNew: ({})
    readonly property bool activityHidden: root.hiddenWidgets.indexOf("activity") >= 0
    readonly property var feed: {
        backend.objectsRevision
        root.notificationItems
        // Read while an Activity card is on home, or Edit home lists its tags.
        if ((root.activityHidden && root.saved.added.length === 0 && !root.editing) || !backend.homeFeed)
            return { rows: [], total: 0 }
        return backend.homeFeed(200)
    }
    readonly property var important: Feed.pinned(root.notificationItems)
    readonly property var hostRows: Feed.hostRows(root.activity)
    readonly property bool feedShown: root.looking && !root.fullPage
    // The feed rows an Activity card on home shows: all of them with
    // Activity, else those of the tags added. Only they are seen.
    readonly property var shownFeedRows: {
        if (!root.activityHidden) return root.feed.rows
        const tags = root.saved.added.map(HomeGrid.tagOf).filter(t => t !== "important")
        return root.feed.rows.filter(r => tags.some(t => Feed.filter([r], t, "").length > 0))
    }
    function noteFeedSeen() {
        if (root.feedShown && root.shownFeedRows.length > 0)
            root.feedNew = Feed.visit(root.feedNew, root.shownFeedRows, refs => backend.markObjectsSeen(refs))
    }
    onFeedChanged: Qt.callLater(root.noteFeedSeen)
    onFeedShownChanged: root.noteFeedSeen()
    onLookingChanged: if (!looking) feedNew = ({})
    // A row's app opens in this tab, as a search result does; a
    // notification is read by it, as in the panel. The object itself needs a
    // host hook (OBJECTS.md).
    function openFeedRow(row) {
        if (row.source === "notification" && root.notificationCenter)
            root.notificationCenter.markRead(row.ref)
        if (row.app) root.launchApp(row.app)
    }
    // The card that had the keys before the grid changed, to give them back.
    property string focusWidget: ""

    function widgetTitle(id) {
        return id === "welcome" ? qsTr("Welcome")
             : id === "recent" ? qsTr("Recent apps")
             : id === "apps" ? qsTr("All apps")
             : id === "activity" ? qsTr("Activity")
             : id === "nodes" ? qsTr("Logos Nodes")
             : id === "mining" ? qsTr("Mining")
             : id === "epoch" ? qsTr("Epoch")
             : id === "resources" ? qsTr("Resources")
             : HomeGrid.isTagWidget(id) ? qsTr("Activity: %1").arg(Feed.tagText(HomeGrid.tagOf(id)))
             : root.appWidgets[id] ? root.fill(qsTr("%1 · %2"), [root.appWidgets[id].title,
                                                                 root.installedApp(HomeGrid.appOf(id)).displayName])
             : id
    }
    function save(hidden, layouts, added) {
        if (typeof homeStore !== "undefined" && homeStore)
            homeStore.layout = JSON.stringify(HomeGrid.settingsOf(hidden, layouts,
                                                                  added === undefined ? root.saved.added : added))
    }
    // `next` becomes the layout for this column count.
    function commit(next) {
        if (next === root.layout) return
        const layouts = Object.assign({}, root.saved.layouts)
        layouts[String(root.columns)] = next
        root.save(root.saved.hidden, layouts)
    }
    // A tag widget is added and removed; one of the four is hidden and shown.
    function hideWidget(id) {
        root.focusWidget = ""
        if (HomeGrid.isAddedWidget(id))
            root.save(root.saved.hidden, root.saved.layouts, root.saved.added.filter(a => a !== id))
        else
            root.save(root.saved.hidden.concat([id]), root.saved.layouts)
    }
    function showWidget(id) {
        if (HomeGrid.isAddedWidget(id))
            root.save(root.saved.hidden, root.saved.layouts, root.saved.added.concat([id]))
        else
            root.save(root.saved.hidden.filter(h => h !== id), root.saved.layouts)
    }
    onEditingChanged: if (!editing) focusWidget = ""

    // The card being dragged or resized: its id, "move" or "resize", where it
    // started (px) and the handle's travel.
    QtObject {
        id: dragging
        property string id: ""
        property string mode: ""
        property real startX: 0
        property real startY: 0
        property real startW: 0
        property real startH: 0
    }

    // Recent apps: closed lately (the host's list), then installed lately
    // (Activity), newest first, installed ones only, at most six; then those of
    // Applications, Package Manager and Settings not already there, so a fresh
    // profile shows those three.
    readonly property var recentApps: {
        const byName = {}
        for (const a of root.apps) byName[a.name] = a
        const out = []
        const seen = {}
        for (const r of (backend.recentlyClosedApps || [])) {
            if (byName[r.name] && !seen[r.name]) { out.push(appTile(byName[r.name])); seen[r.name] = true }
        }
        for (const e of root.activity) {
            if (e.kind === "installed" && byName[e.app] && !seen[e.app]) { out.push(appTile(byName[e.app])); seen[e.app] = true }
        }
        // As many as fill a line; the widget shows what fits.
        return out.slice(0, 24).concat(systemApps)
    }

    // Home's scroll bar, on the window's right edge beside the scrolling area.
    ScrollBar {
        id: pageBar
        objectName: "newTab.scrollBar"
        anchors.right: parent.right
        y: mainColumn.y + scroller.y
        height: scroller.height
        policy: ScrollBar.AsNeeded
    }

    // A press outside the search and its dropdown closes the dropdown and
    // goes on to what is under it.
    MouseArea {
        anchors.fill: parent
        z: 1
        enabled: root.dropdownShown
        onPressed: mouse => {
            if (!searchRow.contains(mapToItem(searchRow, mouse.x, mouse.y))
                && !suggestionsBox.contains(mapToItem(suggestionsBox, mouse.x, mouse.y)))
                d.dropdownOpen = false
            mouse.accepted = false
        }
    }

    ColumnLayout {
        id: mainColumn
        anchors.top: parent.top
        anchors.topMargin: Theme.spacing.large
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.searchInBar ? 0 : Theme.spacing.xlarge
        anchors.horizontalCenter: parent.horizontalCenter
        // The page margin for this width (16 on a phone).
        width: Math.min(parent.width - Theme.pageMargin(parent.width) * 2, 1360)
        spacing: Theme.spacing.large

        // The address bar row: the search, then Basecamp's own apps and
        // Edit home. Over the page (z), so its dropdown is too.
        RowLayout {
            id: searchRow
            objectName: "newTab.searchRow"
            visible: !root.searchInBar
            Layout.fillWidth: true
            z: 2
            spacing: Theme.spacing.small

            LogosSearchBar {
                id: search
                objectName: "newTab.search"
                focus: !root.searchInBar
                Layout.fillWidth: true
                placeholderText: qsTr("Search Basecamp")
                // The phone bar's magnifier, on desktop too.
                iconSource: BasecampIcons.search
                onSubmitted: {
                    if (root.dropdownShown) d.enterCurrent()
                    else root.openFirst()
                }
                Keys.onDownPressed: event => {
                    if (root.fullPage) { event.accepted = d.focusRow(0); return }
                    if (root.dropdownShown) d.moveCurrent(1)
                    else if (root.query.length > 0) { d.current = 0; d.dropdownOpen = true }
                    event.accepted = root.query.length > 0
                }
                Keys.onUpPressed: event => {
                    event.accepted = root.dropdownShown
                    if (root.dropdownShown) d.moveCurrent(-1)
                }
                Keys.onEscapePressed: event => { event.accepted = root.escapeSearch() }

                // Typing opens the dropdown at its first row.
                Connections {
                    target: search.textInput
                    function onTextEdited() {
                        d.current = 0
                        d.dropdownOpen = search.text.trim().length > 0
                    }
                    function onActiveFocusChanged() {
                        if (!search.textInput.activeFocus) d.dropdownOpen = false
                    }
                }

                SearchSuggestions {
                    id: suggestionsBox
                    objectName: "newTab.suggestions"
                    visible: root.dropdownShown
                    anchors.top: parent.bottom
                    anchors.topMargin: Theme.spacing.tiny
                    width: parent.width
                    height: implicitHeight
                    // Never past the window's bottom.
                    maxHeight: Math.max(Theme.size.touchTarget * 2,
                                        root.height - search.mapToItem(root, 0, search.height).y
                                        - Theme.spacing.tiny - Theme.spacing.large)
                    rows: root.suggestions
                    typed: root.typed
                    current: d.current
                    onActivated: row => root.activate(row)
                    onShowAllRequested: root.openShowAll()
                }
            }

            Repeater {
                model: root.systemApps
                delegate: BarButton {
                    required property var modelData
                    objectName: "newTab.bar." + modelData.key.slice(4)
                    iconSource: modelData.glyph
                    label: modelData.label
                    onClicked: root.open(modelData)
                }
            }

            // Edit home: the layout icon, lit while editing.
            BarButton {
                objectName: "newTab.edit"
                iconSource: BasecampIcons.layout
                lit: root.editing
                label: root.editing ? qsTr("Done editing home") : qsTr("Edit home")
                onClicked: root.editing = !root.editing
            }
        }

        // The widgets, or the full results page, scroll under the search.
        Flickable {
            id: scroller
            objectName: "newTab.scroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: body.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            // Its bar is on the window's edge (pageBar), not the column's.
            ScrollBar.vertical: pageBar

        Column {
            id: body
            width: scroller.width
            spacing: Theme.spacing.large

            // The full results page: one row per result.
            Column {
                id: resultsColumn
                objectName: "newTab.results"
                visible: root.fullPage && root.results.length > 0
                width: Math.min(body.width, 640)
                x: (body.width - width) / 2
                spacing: Theme.spacing.tiny

                // A pill per type that matches, with how many (#27).
                Flow {
                    objectName: "newTab.pills"
                    visible: root.pills.length > 0
                    width: parent.width
                    spacing: Theme.spacing.small
                    bottomPadding: Theme.spacing.small
                    Repeater {
                        model: root.pills
                        delegate: FilterPill {
                            required property var modelData
                            objectName: "newTab.pill." + modelData.type
                            text: root.typeLabel(modelData.type) + "  " + modelData.count
                            checked: root.pill === modelData.type
                            onClicked: root.pill = root.pill === modelData.type ? "" : modelData.type
                        }
                    }
                }
                Repeater {
                    id: resultsRepeater
                    model: resultsColumn.visible ? root.results : []
                    delegate: Column {
                        id: resultItem
                        required property var modelData
                        required property int index
                        readonly property bool first: index === 0
                            || root.results[index - 1].section !== modelData.section
                        readonly property Item row: resultRow
                        width: resultsColumn.width
                        SectionLabel {
                            visible: resultItem.first
                            topPadding: resultItem.index > 0 ? Theme.spacing.medium : 0
                            bottomPadding: Theme.spacing.tiny
                            text: root.sectionTitle(resultItem.modelData.section)
                        }
                        ResultRow {
                            id: resultRow
                            objectName: "newTab.result." + resultItem.modelData.key
                            width: resultsColumn.width
                            result: resultItem.modelData
                            typed: root.typed
                            onActivated: root.activate(resultItem.modelData)
                            Keys.onUpPressed: { if (!d.focusRow(resultItem.index - 1)) root.focusSearch() }
                            Keys.onDownPressed: d.focusRow(resultItem.index + 1)
                            Keys.onEscapePressed: root.focusSearch()
                            // Typing on a row types in the search.
                            Keys.onPressed: event => {
                                if (event.text.length > 0 && event.text.charCodeAt(0) >= 32
                                    && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
                                    search.text += event.text
                                    root.focusSearch()
                                    event.accepted = true
                                }
                            }
                        }
                    }
                }
            }

            LogosText {
                objectName: "newTab.noMatch"
                visible: root.fullPage && root.results.length === 0
                width: body.width
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: qsTr("Nothing matches “%1”.").arg(root.typed)
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.Wrap
            }

            // ── Widgets (#49-#54) ───────────────────────────────────────
            // Edit home's chips to show a hidden widget again; at phone
            // width Edit home itself, which has no search row.
            Flow {
                id: editBar
                objectName: "newTab.editBar"
                visible: !root.fullPage && (root.searchInBar || (root.editing && root.addableWidgets.length > 0))
                width: body.width
                spacing: Theme.spacing.small
                layoutDirection: Qt.RightToLeft

                BarButton {
                    objectName: "newTab.edit.phone"
                    visible: root.searchInBar
                    implicitWidth: Theme.size.touchTarget
                    implicitHeight: Theme.size.touchTarget
                    iconSource: BasecampIcons.layout
                    lit: root.editing
                    label: root.editing ? qsTr("Done editing home") : qsTr("Edit home")
                    onClicked: root.editing = !root.editing
                }
                // One Add widget: a menu of the hidden widgets and the tags.
                LogosButton {
                    id: addWidget
                    objectName: "newTab.addWidget"
                    visible: root.editing && root.addableWidgets.length > 0
                    text: qsTr("Add widget")
                    onClicked: addMenu.popupUnder(addWidget)
                    LogosMenu {
                        id: addMenu
                        objectName: "newTab.addMenu"
                        Repeater {
                            model: root.addableWidgets
                            delegate: LogosMenuItem {
                                required property string modelData
                                objectName: "newTab.show." + modelData
                                text: root.widgetTitle(modelData)
                                onTriggered: root.showWidget(modelData)
                            }
                        }
                    }
                }
            }

            Item {
                id: gridArea
                objectName: "newTab.widgets"
                visible: !root.fullPage
                width: body.width
                height: Math.max(0, HomeGrid.rowsOf(root.layout) * root.pitchY - root.gap)
                    + (dragging.id !== "" ? root.pitchY * HomeGrid.kRowSteps * 2 : 0)

                readonly property real columnWidth:
                    (width - (root.columns - 1) * root.gap) / root.columns

                LogosText {
                    visible: root.layout.blocks.length === 0
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Home has no widgets. Edit home adds them back.")
                    color: Theme.palette.textSecondary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.Wrap
                }

                Repeater {
                    model: root.layout.blocks
                    delegate: WidgetCard {
                        required property var modelData
                        block: modelData
                    }
                }
            }
        }
        }
    }

    // One widget on the grid. In Edit home a plate over it takes the
    // pointer: drag it to move the card, its corner to resize it, its x to
    // hide it; the keys do the same (#54).
    component WidgetCard: FocusScope {
        id: card

        required property var block
        readonly property string wid: block.id
        readonly property bool held: dragging.id === wid
        readonly property var limits: HomeGrid.sizeLimits(block, root.columns, gridArea.columnWidth, root.gap,
                                                          root.fitRows, root.needRows)

        objectName: "newTab.widget." + wid
        x: held ? dragging.startX + (dragging.mode === "move" ? mover.activeTranslation.x : 0)
                : block.x * root.pitchX
        y: held ? dragging.startY + (dragging.mode === "move" ? mover.activeTranslation.y : 0)
                : block.y * root.pitchY
        width: held && dragging.mode === "resize"
               ? Math.max(gridArea.columnWidth, dragging.startW + sizer.activeTranslation.x)
               : block.w * root.pitchX - root.gap
        height: held && dragging.mode === "resize"
                ? Math.max(card.limits.minH * root.pitchY - root.gap, dragging.startH + sizer.activeTranslation.y)
                : block.h * root.pitchY - root.gap
        z: held ? 2 : activeFocus ? 1 : 0
        Behavior on x { enabled: !card.held; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        Behavior on y { enabled: !card.held; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

        activeFocusOnTab: root.editing
        Accessible.role: Accessible.Grouping
        Accessible.name: root.widgetTitle(wid)
        onActiveFocusChanged: if (activeFocus && root.editing) root.focusWidget = wid
        Component.onCompleted: if (root.editing && root.focusWidget === wid) forceActiveFocus()

        Keys.enabled: root.editing
        Keys.onPressed: event => {
            const dx = event.key === Qt.Key_Left ? -1 : event.key === Qt.Key_Right ? 1 : 0
            const dy = event.key === Qt.Key_Up ? -1 : event.key === Qt.Key_Down ? 1 : 0
            if (dx !== 0 || dy !== 0) {
                root.focusWidget = card.wid
                root.commit(event.modifiers & Qt.ShiftModifier
                            ? HomeGrid.keyResize(root.layout, card.wid, dx, dy, card.limits)
                            : HomeGrid.keyMove(root.layout, card.wid, dx, dy))
                event.accepted = true
            } else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
                root.hideWidget(card.wid)
                event.accepted = true
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: Theme.spacing.radiusXlarge
            color: Theme.palette.backgroundSecondary
            border.width: card.activeFocus ? Theme.size.focusWidth : Theme.size.borderWidth
            border.color: card.activeFocus ? Theme.palette.focus : Theme.palette.borderSubtle
        }

        Loader {
            anchors.fill: parent
            anchors.leftMargin: root.cardPadding(card.wid)
            anchors.rightMargin: root.cardPadding(card.wid)
            anchors.topMargin: root.cardPaddingV(card.wid)
            anchors.bottomMargin: root.cardPaddingV(card.wid)
            enabled: !root.editing
            clip: true
            // The card's height its content needs, padding and all.
            readonly property real need: item ? item.implicitHeight + anchors.topMargin + anchors.bottomMargin : 0
            onNeedChanged: if (item) root.noteNeed(card.wid, need)
            sourceComponent: card.wid === "welcome" ? welcomeWidget
                           : card.wid === "recent" ? recentWidget
                           : card.wid === "apps" ? appsWidget
                           : card.wid === "activity" ? activityWidget
                           : card.wid === "nodes" ? nodesWidget
                           : card.wid === "mining" ? miningWidget
                           : card.wid === "epoch" ? epochWidget
                           : card.wid === "resources" ? resourcesWidget
                           : HomeGrid.isTagWidget(card.wid) ? tagActivityWidget
                           : HomeGrid.isAppWidget(card.wid) ? appWidget : null
            onLoaded: {
                if (HomeGrid.isTagWidget(card.wid)) item.tag = HomeGrid.tagOf(card.wid)
                if (HomeGrid.isAppWidget(card.wid)) item.key = card.wid
            }
        }

        // Edit home: the card's name on a plate that moves it.
        Rectangle {
            objectName: "newTab.plate." + card.wid
            anchors.fill: parent
            visible: root.editing
            radius: Theme.spacing.radiusXlarge
            color: Theme.palette.surfaceRaised
            opacity: 0.94
            border.width: card.held ? Theme.size.focusWidth : 0
            border.color: Theme.palette.primary

            LogosText {
                anchors.centerIn: parent
                width: parent.width - Theme.size.touchTarget * 2
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: root.widgetTitle(card.wid)
                font.pixelSize: Theme.typography.subtitleText
                font.weight: Theme.typography.weightMedium
            }
            DragHandler {
                id: mover
                target: null
                enabled: root.editing
                onActiveChanged: {
                    if (active) {
                        dragging.mode = "move"
                        dragging.startX = card.x
                        dragging.startY = card.y
                        dragging.id = card.wid
                    } else if (dragging.id === card.wid) {
                        const cell = HomeGrid.dropCell(card.x, card.y, root.pitchX, root.pitchY,
                                                       root.columns, card.block.w)
                        dragging.id = ""
                        root.commit(HomeGrid.place(root.layout, card.wid, cell.x, cell.y))
                    }
                }
            }
            LogosIconButton {
                objectName: "newTab.hide." + card.wid
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: Theme.spacing.tiny
                width: Theme.size.touchTarget
                height: Theme.size.touchTarget
                iconSource: LogosIcons.close
                // Brightens on hover, as the tabs' ✕ does.
                iconColor: isActive ? Theme.palette.text : Theme.palette.textTertiary
                flat: true
                focusPolicy: Qt.NoFocus
                Accessible.name: qsTr("Hide %1").arg(root.widgetTitle(card.wid))
                onClicked: root.hideWidget(card.wid)
            }
            // The corner that resizes the card: a touch target, a grip drawn
            // in it. None on a card of fixed size (Welcome).
            Item {
                objectName: "newTab.resize." + card.wid
                visible: card.limits.minW !== card.limits.maxW || card.limits.minH !== card.limits.maxH
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                width: Theme.size.touchTarget
                height: Theme.size.touchTarget
                Accessible.role: Accessible.Grip
                Accessible.name: qsTr("Resize %1").arg(root.widgetTitle(card.wid))
                // A corner bracket in the card's corner.
                Rectangle {
                    x: parent.width - Theme.spacing.small - Theme.spacing.medium
                    y: parent.height - Theme.spacing.small
                    width: Theme.spacing.medium
                    height: Theme.size.focusWidth
                    color: Theme.palette.textSecondary
                }
                Rectangle {
                    x: parent.width - Theme.spacing.small
                    y: parent.height - Theme.spacing.small - Theme.spacing.medium
                    width: Theme.size.focusWidth
                    height: Theme.spacing.medium + Theme.size.focusWidth
                    color: Theme.palette.textSecondary
                }
                HoverHandler { cursorShape: Qt.SizeFDiagCursor }
                DragHandler {
                    id: sizer
                    target: null
                    onActiveChanged: {
                        if (active) {
                            dragging.mode = "resize"
                            dragging.startX = card.x
                            dragging.startY = card.y
                            dragging.startW = card.width
                            dragging.startH = card.height
                            dragging.id = card.wid
                        } else if (dragging.id === card.wid) {
                            const size = HomeGrid.snapSize(card.width, card.height, root.pitchX, root.pitchY,
                                                           root.gap, card.limits)
                            dragging.id = ""
                            root.commit(HomeGrid.resize(root.layout, card.wid, size.w, size.h))
                        }
                    }
                }
            }
        }
    }

    // Welcome (docs/experiments/MOBILE.md "Welcome"): three first steps, each
    // saying Open or Install from what is really installed (homeSearch.app),
    // "checking" until the catalog has answered, then "unavailable" for an app
    // it does not have.
    readonly property var welcomeSteps: {
        root.appsRevision
        const checking = !root.catalogAsked || backend.appsLoading === true
        const step = (id, title, text, app, fallbackTitle) => {
            const a = typeof homeSearch !== "undefined" && homeSearch ? homeSearch.app(app) : ({})
            const action = a.state === "running" || a.state === "installed" ? "open"
                         : a.state === "available" ? "install" : checking ? "checking" : "unavailable"
            return { id: id, title: title, text: text, app: app, appTitle: a.title || fallbackTitle,
                     repositoryUrl: a.repositoryUrl || "", action: action,
                     icon: a.icon || "", fullBleed: a.fullBleed === true, glyph: false }
        }
        return [
            step("node", qsTr("Run a node"), qsTr("Get your first test tokens by running a node."),
                 "blockchain_ui", qsTr("Blockchain")),
            step("chat", qsTr("Chat privately"), qsTr("Encrypted one-to-one chat, peer to peer."),
                 "chat_ui", qsTr("Chat")),
            step("storage", qsTr("Keep files"), qsTr("Store and share files, peer to peer."),
                 "storage_ui", qsTr("Storage")),
            { id: "apps", title: qsTr("Browse apps"), text: qsTr("Install apps from the catalog."),
              app: "sys:applications", appTitle: qsTr("Applications"), repositoryUrl: "", action: "open",
              icon: BasecampIcons.dashboard, glyph: true }
        ]
    }
    function welcomeStep(step) {
        if (step.action === "install") root.installApp(step.app, step.repositoryUrl)
        else if (step.action === "open") root.open({ key: step.app })
    }
    Component {
        id: welcomeWidget
        WelcomeCard {
            objectName: "newTab.welcome"
            steps: root.welcomeSteps
            stacked: root.columns === 1
            paired: root.columns === 2
            Component.onCompleted: root.askCatalog()
            onStepActivated: step => root.welcomeStep(step)
            onDismissed: root.hideWidget("welcome")
        }
    }
    Component {
        id: recentWidget
        Column {
            spacing: root.labelGap("recent")
            SectionLabel {
                objectName: "newTab.recentLabel"
                text: qsTr("Recent apps")
            }
            // One line: as many as fit across.
            Row {
                id: recentRow
                objectName: "newTab.recent"
                width: parent.width
                Repeater {
                    model: root.recentApps.slice(0, root.perLine(recentRow.width))
                    delegate: Tile {
                        required property var modelData
                        objectName: "newTab.recent." + modelData.key
                        app: modelData
                        compact: true
                        width: recentRow.width / root.perLine(recentRow.width)
                    }
                }
            }
        }
    }
    Component {
        id: appsWidget
        ColumnLayout {
            spacing: Theme.spacing.tiny
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.medium
                SectionLabel {
                    objectName: "newTab.appsLabel"
                    text: qsTr("All apps")
                }
                Item { Layout.fillWidth: true }
                LogosLink {
                    objectName: "newTab.manageRepositories"
                    text: qsTr("Manage repositories")
                    underline: false
                    onActivated: root.openSystemApp("sys:repositories")
                    // The size of the title beside it (LogosLink has no size
                    // of its own: a gap in the design system).
                    Component.onCompleted: labelItem.font.pixelSize = Theme.typography.secondaryText
                }
            }
            LogosText {
                visible: root.apps.length === 0
                Layout.fillWidth: true
                text: qsTr("No apps yet. Find some in Applications.")
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.Wrap
            }
            // Every app: the card is as tall as they need (fitRows).
            Flow {
                id: allApps
                objectName: "newTab.grid"
                Layout.fillWidth: true
                Repeater {
                    model: root.shownApps
                    delegate: Tile {
                        required property var modelData
                        objectName: "newTab.app." + modelData.key
                        app: modelData
                        width: allApps.width / root.perLine(allApps.width)
                    }
                }
            }
            // The card's spare height (its rows round up) goes under the apps.
            Item { Layout.fillHeight: true }
        }
    }
    Component {
        id: activityWidget
        AppFeed {
            objectName: "newTab.activity"
            important: root.important
            rows: Feed.merge(root.feed.rows, root.hostRows)
            total: root.feed.total + root.hostRows.length
            apps: root.apps
            newIds: root.feedNew
            onClearRequested: { backend.clearFeed(); activityLog.clear() }
            onActivated: row => root.openFeedRow(row)
            onDone: row => root.notificationCenter.done(row.ref)
            onAllDone: root.notificationCenter.doneAll()
            onDismissed: row => root.notificationCenter.dismiss(row.ref)
        }
    }
    // Logos Nodes (NodesCard): read while the card is on a home in view.
    readonly property var nodeStatus: backend.nodeStatus || null
    // Every widget NodeStatus feeds: Logos Nodes, Mining, Epoch, Resources.
    readonly property bool nodesShown: root.looking && !root.fullPage
        && ["nodes", "mining", "epoch", "resources"].some(id => root.shownWidgets.indexOf(id) >= 0)
    onNodesShownChanged: if (root.nodeStatus) root.nodeStatus.active = root.nodesShown
    Component {
        id: nodesWidget
        NodesCard {
            objectName: "newTab.nodes"
            nodes: root.nodeStatus ? root.nodeStatus.nodes : []
            apps: {
                root.appsRevision
                const out = {}
                for (const n of nodes)
                    out[n.app] = typeof homeSearch !== "undefined" && homeSearch ? homeSearch.app(n.app) : ({})
                return out
            }
            onStopRequested: id => root.nodeStatus.stop(id)
            onOpenRequested: app => root.open({ key: app })
            onInstallRequested: (app, url) => root.installApp(app, url)
        }
    }
    Component {
        id: miningWidget
        MiningCard {
            objectName: "newTab.mining"
            chain: root.nodeStatus ? root.nodeStatus.chain : ({})
            nodeOnline: {
                const n = root.nodeStatus ? root.nodeStatus.nodes.find(x => x.id === "blockchain") : null
                return !!n && n.state === "running"
            }
            onMiningRequested: on => root.nodeStatus.setMining(on)
            onAutoClaimRequested: on => root.nodeStatus.setAutoClaim(on)
            onClaimRequested: root.nodeStatus.claim()
            onOpenRequested: root.open({ key: "blockchain_ui" })
        }
    }
    Component {
        id: epochWidget
        EpochCard {
            objectName: "newTab.epoch"
            time: root.nodeStatus ? root.nodeStatus.chain.time || ({}) : ({})
            ticking: root.nodesShown
        }
    }
    Component {
        id: resourcesWidget
        ResourcesCard {
            objectName: "newTab.resources"
            rows: root.nodeStatus ? root.nodeStatus.resources : []
            nameOf: name => backend.displayNameFor ? backend.displayNameFor(name) || name : name
        }
    }
    // Activity for one tag: Important is the tier of what is important alone;
    // another tag the feed's rows with it (Feed.filter, the pills' rule).
    Component {
        id: tagActivityWidget
        AppFeed {
            property string tag: ""
            readonly property var tagRows: tag === "important" ? []
                : Feed.filter(Feed.merge(root.feed.rows, root.hostRows), tag, "")
            objectName: "newTab.activity." + tag
            title: root.widgetTitle(HomeGrid.kTagPrefix + tag)
            clearable: false
            singleTier: true
            emptyText: tag === "important" ? qsTr("Nothing important. What needs you shows up here until you have seen it.")
                                           : qsTr("Nothing here yet.")
            important: tag === "important" ? root.important : []
            rows: tagRows
            total: tagRows.length
            apps: root.apps
            newIds: root.feedNew
            onActivated: row => root.openFeedRow(row)
            onDone: row => root.notificationCenter.done(row.ref)
            onAllDone: root.notificationCenter.doneAll()
            onDismissed: row => root.notificationCenter.dismiss(row.ref)
        }
    }

    // A widget an installed app provides: what it last showed, its buttons
    // back to it alone (the host's widgetAction).
    Component {
        id: appWidget
        AppWidgetCard {
            property string key: ""
            readonly property var app: root.installedApp(HomeGrid.appOf(key))
            objectName: "newTab.appWidget." + key
            widget: root.appWidgets[key] || ({})
            appName: app.displayName || app.name
            appIcon: app.iconPath || ""
            appFullBleed: app.supportsFullBleedIcon === true
            onOpenRequested: root.open({ key: app.name })
            onActionRequested: action => backend.widgetAction(widget.app, widget.id, action)
            onRemoveRequested: root.hideWidget(key)
        }
    }

    component SectionLabel: LogosText {
        font.pixelSize: Theme.typography.secondaryText
        font.weight: Theme.typography.weightMedium
        color: Theme.palette.textSecondary
    }

    // One app: { key, label } and either `artwork` (an installed app's icon)
    // or `glyph` (the shell's own apps).
    component Tile: AbstractButton {
        id: tile

        required property var app
        // In Recent apps' one row: no room under the name.
        property bool compact: false
        readonly property string artwork: app.artwork || ""
        readonly property bool loading: (backend.loadingModules || []).indexOf(app.key) >= 0

        width: root.pitch
        height: root.tileHeight(compact ? "recent" : "")
        hoverEnabled: true
        Accessible.name: tile.app.label
        onClicked: root.open(tile.app)

        Rectangle {
            anchors.fill: parent
            anchors.margins: Theme.spacing.tiny
            radius: Theme.spacing.radiusLarge
            color: tile.pressed ? Theme.palette.backgroundTertiary : Theme.palette.backgroundSecondary
            opacity: tile.hovered ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 120 } }
        }

        Item {
            id: art
            width: root.tileSize
            height: root.tileSize
            anchors.horizontalCenter: parent.horizontalCenter
            y: tile.hovered ? 8 : 12
            Behavior on y { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

            // The shell's own apps: their glyph on a plate.
            Rectangle {
                anchors.fill: parent
                visible: !!tile.app.glyph
                radius: Theme.spacing.radiusLarge
                color: tile.pressed ? Theme.palette.primary : Theme.palette.surfaceRaised

                LogosIcon {
                    anchors.centerIn: parent
                    width: 30
                    height: 30
                    source: tile.app.glyph || ""
                    color: tile.pressed ? Theme.palette.primaryForeground : Theme.palette.text
                    brightness: 1.0
                }
            }

            // An installed app: its icon, or its letters when it has none.
            LogosTile {
                anchors.centerIn: parent
                visible: !tile.app.glyph && !tile.loading
                label: tile.app.label
                source: tile.artwork
                fallbackColor: Theme.palette.surfaceRaised
                insetArtwork: !tile.app.fullBleed
                interactive: false
                tileSize: root.tileSize
            }

            BusyIndicator {
                anchors.centerIn: parent
                width: 28
                height: 28
                running: tile.loading
                visible: tile.loading
            }
        }

        LogosText {
            anchors.top: art.bottom
            anchors.topMargin: Theme.spacing.small
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - 2
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: tile.app.label
            font.pixelSize: Theme.typography.secondaryText
            color: tile.hovered ? Theme.palette.text : Theme.palette.textSecondary
        }
    }
}
