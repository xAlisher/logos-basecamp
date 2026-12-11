import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons
import Basecamp.Icons

import "SearchHighlight.js" as Highlight
import "HomeGrid.js" as HomeGrid
import "Feed.js" as Feed

// Basecamp's home (the "Basecamp" tab): search, and under it a grid of
// widgets: Recent apps, Feed, Notifications, Activity and All apps (see
// Widgets below). The Feed is what apps published and posted, newest first
// (backend.homeFeed, docs/experiments/OBJECTS.md "Feed"). Applications,
// Package Manager and Settings are listed like any app.
// Picking a tile asks the shell to turn the current home tab into that app.
// Activity stays in the tab bar's Activity panel too (ActivityPanel.qml).
// At phone width (searchInBar, set by the shell) the one bar at the bottom is
// the search (barQuery) and the grid has one column.
//
// Typing shows the apps that match as rows (basecamp-experiments#32): the
// installed ones, Running or with Open, and the catalog's with Install
// (`homeSearch`, src/HomeSearch), the match marked (#46). Down from the search
// moves into the rows, Up and Down along them, Enter opens one, Up from the
// first or Esc goes back to the search, and typing on a row types in the
// search (#48).
Rectangle {
    id: root

    signal openSystemApp(string key)
    signal launchApp(string name)
    // An app from the catalog: its install dialog.
    signal installApp(string name, string repositoryUrl)

    function focusSearch() { search.forceActiveFocus() }
    function clearSearch() { search.text = "" }
    // Esc on home: a focused row goes back to the search, then the text goes.
    // True when it did something.
    function escapeSearch() {
        if (root.editing) { root.editing = false; root.focusSearch(); return true }
        if (d.rowFocused()) { root.focusSearch(); return true }
        if (root.pill !== "") { root.pill = ""; return true }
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

    function matches(label) {
        return root.query.length === 0 || label.toLowerCase().indexOf(root.query) >= 0
    }
    // Every app that matches what is typed: installed ones, then the shell's.
    readonly property var shownApps: apps.map(appTile).concat(systemApps).filter(t => matches(t.label))

    function openFirst() {
        if (root.query.length > 0) {
            if (root.results.length > 0) root.activate(root.results[0])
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
    // { key, title, icon, fullBleed, glyph, state, repositoryUrl }, best first:
    // the installed and catalog apps, then Basecamp's own.
    // ── Typed results (shell objects, docs/experiments/OBJECTS.md) ──────
    // What apps published for search (basecamp.objects.publish), ranked by
    // the host (backend.searchObjects). A type pill narrows them to one type
    // and lists the apps that have that type (#36); Esc or the pill again
    // clears it.
    property string pill: ""
    onQueryChanged: if (query.length === 0) pill = ""
    readonly property var objectCounts: {
        backend.objectsRevision
        return root.query.length > 0 && backend.objectCounts ? backend.objectCounts(root.typed) : ({})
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
    // The name an app shows, for the tile of what it published.
    function appTitle(name) {
        for (const a of root.apps)
            if (a.name === name) return a.displayName || a.name
        return name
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

    // { key, title, subtitle, icon, fullBleed, glyph, state, repositoryUrl,
    // section, app, type }, in sections: what apps published ("objects"),
    // then apps that match ("apps"), or with a pill the apps with that type
    // ("related"). `state` is running / installed / available, or "object".
    readonly property var results: {
        root.appsRevision
        backend.objectsRevision
        if (root.query.length === 0) return []
        const objects = backend.searchObjects
            ? backend.searchObjects(root.typed, root.pill ? { types: [root.pill] } : {}, root.pill ? 30 : 6) : []
        const out = objects.map(o => ({ key: o.id, title: o.title || "", subtitle: o.subtitle || "",
                                        icon: o.icon || "", fullBleed: o.iconFullBleed === true, glyph: "",
                                        state: "object", repositoryUrl: "", section: "objects",
                                        app: o.app, type: o.type, appTitle: root.appTitle(o.app) }))
        if (root.pill) {
            for (const r of (backend.appsWithType ? backend.appsWithType(root.pill) : [])) {
                const row = root.appRow(r.app, "related")
                if (row) out.push(row)
            }
            return out
        }
        const found = typeof homeSearch !== "undefined" && homeSearch
            ? homeSearch.findApps(root.typed, 8) : []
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
    function sectionTitle(section) {
        return section === "objects" ? (root.pill ? root.typeLabel(root.pill) : qsTr("In your apps"))
             : section === "related" ? qsTr("Apps with %1").arg(root.typeLabel(root.pill).toLowerCase())
             : qsTr("Apps")
    }
    function activate(r) {
        if (r.state === "object")
            root.launchApp(r.app)          // its app; the object itself needs a host hook (OBJECTS.md)
        else if (r.state === "available")
            root.installApp(r.key, r.repositoryUrl)
        else
            root.open({ key: r.key })
    }

    QtObject {
        id: d
        function rowFocused() {
            const w = root.Window.window
            const f = w ? w.activeFocusItem : null
            for (let it = f; it; it = it.parent)
                if (it === resultsColumn) return true
            return false
        }
        function focusRow(i) {
            const item = resultsRepeater.itemAt(i)
            const row = item ? item.children[1] : null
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
    Component.onCompleted: search.textInput.cursorDelegate = calmCursor

    readonly property var activity: typeof activityLog !== "undefined" && activityLog ? activityLog.entries : []

    // ── Widgets (basecamp-experiments#49-#54) ───────────────────────────
    // Home under the search is a grid of widgets (HomeGrid.js): as many
    // columns as the width takes, rows of one height. Edit home moves a card
    // (drag it, or arrow keys), resizes it (its corner, or Shift and arrows)
    // and hides it (its x, or Delete); Done or Esc ends it. Home keeps one
    // layout per column count (homeStore, src/HomeLayoutStore). A widget
    // with nothing to show says what will show up there.
    property bool editing: false
    readonly property int gap: Theme.spacing.medium
    readonly property int pitchY: HomeGrid.kRowHeight + gap
    readonly property real pitchX: gridArea.columnWidth + gap
    readonly property int columns: HomeGrid.columnsFor(gridArea.width)
    readonly property var saved: HomeGrid.fromSettings(HomeGrid.parse(
        typeof homeStore !== "undefined" && homeStore ? homeStore.layout : ""))
    readonly property var hiddenWidgets: saved.hidden
    readonly property var layout: HomeGrid.layoutFor(saved.layouts, columns,
        HomeGrid.widgetIds().filter(id => saved.hidden.indexOf(id) < 0))
    readonly property var notificationCenter: backend.notifications || null
    readonly property var notificationItems: notificationCenter ? notificationCenter.items : []

    // ── Feed (SHELL-OBJECTS-SPEC §7) ────────────────────────────────────
    // What apps published and posted, newest first, at most 200 (the host's
    // cap); `total` is how many there were. Rows new on this visit keep a
    // dot (feedNew) after home marks them seen; a visit ends when home is
    // left (`looking`, set by the shell).
    property bool looking: true
    property var feedNew: ({})
    readonly property var feed: {
        backend.objectsRevision
        root.notificationItems
        if (root.hiddenWidgets.indexOf("feed") >= 0 || !backend.homeFeed) return { rows: [], total: 0 }
        return backend.homeFeed(200)
    }
    readonly property bool feedShown: root.looking && root.query.length === 0
        && root.hiddenWidgets.indexOf("feed") < 0
    function noteFeedSeen() {
        if (root.feedShown)
            root.feedNew = Feed.visit(root.feedNew, root.feed.rows, refs => backend.markObjectsSeen(refs))
    }
    onFeedChanged: Qt.callLater(root.noteFeedSeen)
    onFeedShownChanged: root.noteFeedSeen()
    onLookingChanged: if (!looking) feedNew = ({})
    // A row's app: a notification is dismissed as the bell does on a click;
    // either way the app opens in this tab, as a search result does. The
    // object itself needs a host hook (OBJECTS.md).
    function openFeedRow(row) {
        if (row.source === "notification" && root.notificationCenter)
            root.notificationCenter.dismiss(row.ref)
        if (row.app) root.launchApp(row.app)
    }
    // The card that had the keys before the grid changed, to give them back.
    property string focusWidget: ""

    function widgetTitle(id) {
        return id === "recent" ? qsTr("Recent apps")
             : id === "apps" ? qsTr("All apps")
             : id === "feed" ? qsTr("Feed")
             : id === "activity" ? qsTr("Activity")
             : id === "notifications" ? qsTr("Notifications") : id
    }
    function save(hidden, layouts) {
        if (typeof homeStore !== "undefined" && homeStore)
            homeStore.layout = JSON.stringify(HomeGrid.settingsOf(hidden, layouts))
    }
    // `next` becomes the layout for this column count.
    function commit(next) {
        if (next === root.layout) return
        const layouts = Object.assign({}, root.saved.layouts)
        layouts[String(root.columns)] = next
        root.save(root.saved.hidden, layouts)
    }
    function hideWidget(id) {
        root.focusWidget = ""
        root.save(root.saved.hidden.concat([id]), root.saved.layouts)
    }
    function showWidget(id) {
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
        return out.slice(0, 6).concat(systemApps)
    }

    ColumnLayout {
        id: mainColumn
        anchors.top: parent.top
        anchors.topMargin: root.searchInBar ? Theme.spacing.large
                                            : Math.max(Theme.size.controlSmall, parent.height * 0.08)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.searchInBar ? 0 : Theme.spacing.xlarge
        anchors.horizontalCenter: parent.horizontalCenter
        // The page margin for this width (16 on a phone).
        width: Math.min(parent.width - Theme.pageMargin(parent.width) * 2, 1360)
        spacing: Theme.spacing.xlarge

        LogosSearchBar {
            id: search
            objectName: "newTab.search"
            visible: !root.searchInBar
            focus: !root.searchInBar
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 640
            // Never wider than the window's content area (a phone is narrower
            // than four tiles).
            Layout.maximumWidth: root.width - Theme.pageMargin(root.width) * 2
            // As the welcome page's search field (WelcomePage.qml searchFieldHeight).
            Layout.preferredHeight: 54
            Layout.maximumHeight: 54
            placeholderText: qsTr("Search apps…")
            shortcutHint: "Ctrl+K"
            onSubmitted: root.openFirst()
            Keys.onReturnPressed: root.openFirst()
            Keys.onEnterPressed: root.openFirst()
            Keys.onDownPressed: event => { event.accepted = d.focusRow(0) }
            Keys.onEscapePressed: event => { event.accepted = root.escapeSearch() }
        }

        // The widgets, or the results, scroll under the search.
        Flickable {
            id: scroller
            objectName: "newTab.scroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: body.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: body
            width: scroller.width
            spacing: Theme.spacing.large

            // With a query: one row per app that matches.
            Column {
                id: resultsColumn
                objectName: "newTab.results"
                visible: root.query.length > 0 && root.results.length > 0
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
                        width: resultsColumn.width
                        SectionLabel {
                            visible: resultItem.first
                            topPadding: resultItem.index > 0 ? Theme.spacing.medium : 0
                            bottomPadding: Theme.spacing.tiny
                            text: root.sectionTitle(resultItem.modelData.section)
                        }
                        ResultRow {
                            objectName: "newTab.result." + resultItem.modelData.key
                            width: resultsColumn.width
                            result: resultItem.modelData
                            rowIndex: resultItem.index
                        }
                    }
                }
            }

            LogosText {
                objectName: "newTab.noMatch"
                visible: root.query.length > 0 && root.results.length === 0
                width: body.width
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Nothing matches “%1”.").arg(root.typed)
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.Wrap
            }

            // ── Widgets (#49-#54) ───────────────────────────────────────
            // Edit home: Done, and a chip per hidden widget to show it again.
            Flow {
                id: editBar
                objectName: "newTab.editBar"
                visible: root.query.length === 0
                width: body.width
                spacing: Theme.spacing.small
                layoutDirection: Qt.RightToLeft

                LogosButton {
                    objectName: "newTab.edit"
                    text: root.editing ? qsTr("Done") : qsTr("Edit home")
                    onClicked: root.editing = !root.editing
                }
                Repeater {
                    model: root.editing ? root.hiddenWidgets : []
                    delegate: LogosButton {
                        required property string modelData
                        objectName: "newTab.show." + modelData
                        text: qsTr("Add %1").arg(root.widgetTitle(modelData))
                        onClicked: root.showWidget(modelData)
                    }
                }
            }

            Item {
                id: gridArea
                objectName: "newTab.widgets"
                visible: root.query.length === 0
                width: body.width
                height: Math.max(0, HomeGrid.rowsOf(root.layout) * root.pitchY - root.gap)
                    + (dragging.id !== "" ? root.pitchY * 2 : 0)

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

    // One app that matches: icon, its name with the match marked, and what it
    // offers: Running (it is open), Open, or Install (from the catalog). The
    // whole row does the same as its button. A keyboard stop (#48).
    component ResultRow: AbstractButton {
        id: row

        required property var result
        required property int rowIndex
        readonly property string state: result.state
        readonly property bool running: state === "running"
        readonly property bool available: state === "available"
        readonly property bool object: state === "object"

        implicitHeight: Math.max(Theme.size.controlLarge + Theme.spacing.small * 2,
                                 Theme.touch ? Theme.size.touchTarget : 0)
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.name: row.result.title + ", " + stateLabel.text
        onClicked: root.activate(row.result)

        Keys.onReturnPressed: root.activate(row.result)
        Keys.onEnterPressed: root.activate(row.result)
        Keys.onUpPressed: { if (!d.focusRow(row.rowIndex - 1)) root.focusSearch() }
        Keys.onDownPressed: d.focusRow(row.rowIndex + 1)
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

        background: Rectangle {
            radius: Theme.spacing.radiusLarge
            color: row.pressed ? Theme.palette.backgroundTertiary
                 : row.hovered || row.activeFocus ? Theme.palette.backgroundSecondary : "transparent"
            border.width: row.activeFocus ? Theme.size.focusWidth : 0
            border.color: Theme.palette.primary
        }

        contentItem: RowLayout {
            spacing: Theme.spacing.medium
            Item {
                Layout.leftMargin: Theme.spacing.small
                implicitWidth: Theme.size.controlLarge
                implicitHeight: Theme.size.controlLarge
                Rectangle {
                    anchors.fill: parent
                    visible: row.result.glyph !== ""
                    radius: Theme.spacing.radiusMedium
                    color: Theme.palette.surfaceRaised
                    LogosIcon {
                        anchors.centerIn: parent
                        width: Theme.size.iconMedium
                        height: Theme.size.iconMedium
                        source: row.result.glyph
                        color: Theme.palette.text
                    }
                }
                LogosTile {
                    anchors.centerIn: parent
                    visible: row.result.glyph === ""
                    // What an app published carries its app's tile.
                    label: row.result.appTitle || row.result.title
                    source: row.result.icon || ""
                    fallbackColor: Theme.palette.surfaceRaised
                    insetArtwork: !row.result.fullBleed
                    interactive: false
                    tileSize: Theme.size.controlLarge
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                LogosText {
                    Layout.fillWidth: true
                    textFormat: Text.StyledText
                    text: Highlight.mark(row.result.title, root.typed, String(Theme.palette.primary))
                    font.pixelSize: Theme.typography.primaryText
                    elide: Text.ElideRight
                }
                LogosText {
                    Layout.fillWidth: true
                    visible: row.result.subtitle !== ""
                    textFormat: Text.StyledText
                    text: Highlight.mark(row.result.subtitle, root.typed, String(Theme.palette.primary))
                    color: Theme.palette.textSecondary
                    font.pixelSize: Theme.typography.secondaryText
                    elide: Text.ElideRight
                }
            }
            LogosText {
                id: stateLabel
                visible: row.running || row.object
                Layout.rightMargin: Theme.spacing.small
                text: row.object ? root.typeLabel(row.result.type)
                    : row.running ? qsTr("Running") : row.available ? qsTr("Install") : qsTr("Open")
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
            }
            LogosButton {
                visible: !row.running && !row.object
                Layout.rightMargin: Theme.spacing.small
                focusPolicy: Qt.NoFocus
                text: stateLabel.text
                onClicked: root.activate(row.result)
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
        readonly property var limits: HomeGrid.sizeLimits(block, root.columns, gridArea.columnWidth, root.gap)

        objectName: "newTab.widget." + wid
        x: held ? dragging.startX + (dragging.mode === "move" ? mover.activeTranslation.x : 0)
                : block.x * root.pitchX
        y: held ? dragging.startY + (dragging.mode === "move" ? mover.activeTranslation.y : 0)
                : block.y * root.pitchY
        width: held && dragging.mode === "resize"
               ? Math.max(gridArea.columnWidth, dragging.startW + sizer.activeTranslation.x)
               : block.w * root.pitchX - root.gap
        height: held && dragging.mode === "resize"
                ? Math.max(HomeGrid.kMinRows * root.pitchY - root.gap, dragging.startH + sizer.activeTranslation.y)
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
            anchors.margins: Theme.spacing.medium
            enabled: !root.editing
            clip: true
            sourceComponent: card.wid === "recent" ? recentWidget
                           : card.wid === "apps" ? appsWidget
                           : card.wid === "feed" ? feedWidget
                           : card.wid === "activity" ? activityWidget
                           : card.wid === "notifications" ? notificationsWidget : null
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
                flat: true
                focusPolicy: Qt.NoFocus
                Accessible.name: qsTr("Hide %1").arg(root.widgetTitle(card.wid))
                onClicked: root.hideWidget(card.wid)
            }
            // The corner that resizes the card: a touch target, a grip drawn in it.
            Item {
                objectName: "newTab.resize." + card.wid
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                width: Theme.size.touchTarget
                height: Theme.size.touchTarget
                Accessible.role: Accessible.Grip
                Accessible.name: qsTr("Resize %1").arg(root.widgetTitle(card.wid))
                // A corner bracket in the card's corner.
                Rectangle {
                    x: parent.width - 18; y: parent.height - 8
                    width: 12; height: Theme.size.focusWidth
                    color: Theme.palette.textSecondary
                }
                Rectangle {
                    x: parent.width - 8; y: parent.height - 18
                    width: Theme.size.focusWidth; height: 12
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

    Component {
        id: recentWidget
        Column {
            spacing: Theme.spacing.tiny
            SectionLabel {
                objectName: "newTab.recentLabel"
                text: qsTr("Recent apps")
            }
            Flow {
                objectName: "newTab.recent"
                width: parent.width
                Repeater {
                    model: root.recentApps
                    delegate: Tile {
                        required property var modelData
                        objectName: "newTab.recent." + modelData.key
                        app: modelData
                    }
                }
            }
        }
    }
    Component {
        id: appsWidget
        ColumnLayout {
            spacing: Theme.spacing.tiny
            SectionLabel {
                objectName: "newTab.appsLabel"
                text: qsTr("All apps")
            }
            LogosText {
                visible: root.apps.length === 0
                Layout.fillWidth: true
                text: qsTr("No apps yet. Find some in Applications.")
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.Wrap
            }
            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentHeight: allApps.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                Flow {
                    id: allApps
                    objectName: "newTab.grid"
                    width: parent.width
                    Repeater {
                        model: root.shownApps
                        delegate: Tile {
                            required property var modelData
                            objectName: "newTab.app." + modelData.key
                            app: modelData
                        }
                    }
                }
            }
        }
    }
    Component {
        id: feedWidget
        AppFeed {
            objectName: "newTab.feed"
            rows: root.feed.rows
            total: root.feed.total
            apps: root.apps
            newIds: root.feedNew
            onActivated: row => root.openFeedRow(row)
            onDismissed: row => { if (root.notificationCenter) root.notificationCenter.dismiss(row.ref) }
        }
    }
    Component {
        id: activityWidget
        ActivityFeed {
            objectName: "newTab.activity"
            entries: root.activity
            apps: root.apps
            scrolls: true
            onClearRequested: activityLog.clear()
        }
    }
    Component {
        id: notificationsWidget
        NotificationsFeed {
            objectName: "newTab.notifications"
            items: root.notificationItems
            apps: root.apps
            onActivated: id => root.notificationCenter.activate(id)
            onDismissed: id => root.notificationCenter.dismiss(id)
            onClearRequested: root.notificationCenter.clearAll()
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
        readonly property string artwork: app.artwork || ""
        readonly property bool loading: (backend.loadingModules || []).indexOf(app.key) >= 0

        width: root.pitch
        height: root.tileSize + 48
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
            width: parent.width - 8
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: tile.app.label
            font.pixelSize: Theme.typography.secondaryText
            color: tile.hovered ? Theme.palette.text : Theme.palette.textSecondary
        }
    }
}
