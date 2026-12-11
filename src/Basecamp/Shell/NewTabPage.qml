import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Basecamp.Icons

import "SearchHighlight.js" as Highlight

// Basecamp's home (the "Basecamp" tab): search, Recent apps and all apps.
// Applications, Package Manager and Settings are listed like any app. Picking
// a tile asks the shell to turn the current home tab into that app. Activity is in the tab
// bar's Activity panel (ActivityPanel.qml).
// At phone width (searchInBar, set by the shell) the one bar at the bottom is
// the search (barQuery) and home shows Recent apps and Activity.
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
        if (d.rowFocused()) { root.focusSearch(); return true }
        if (!root.searchInBar && search.text.length > 0) { search.text = ""; return true }
        return false
    }

    property bool searchInBar: false
    property string barQuery: ""
    readonly property string typed: searchInBar ? barQuery : search.text
    readonly property string query: typed.trim().toLowerCase()
    // Phone home with nothing typed: Recent apps and Activity, not every app.
    readonly property bool feed: searchInBar && query.length === 0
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
    readonly property var results: {
        root.appsRevision
        if (root.query.length === 0) return []
        const found = typeof homeSearch !== "undefined" && homeSearch
            ? homeSearch.findApps(root.typed, 8) : []
        const out = found.map(a => ({ key: a.name, title: a.title, icon: a.icon, fullBleed: a.fullBleed,
                                      glyph: "", state: a.state, repositoryUrl: a.repositoryUrl || "" }))
        for (const sys of root.systemApps)
            if (root.wordMatch(sys.label, root.typed))
                out.push({ key: sys.key, title: sys.label, icon: "", fullBleed: false,
                           glyph: sys.glyph, state: "installed", repositoryUrl: "" })
        return out
    }
    function activate(r) {
        if (r.state === "available")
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
            const row = resultsRepeater.itemAt(i)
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
        width: Math.min(parent.width - Theme.pageMargin(parent.width) * 2, 880)
        spacing: Theme.spacing.xlarge

        LogosSearchBar {
            id: search
            objectName: "newTab.search"
            visible: !root.searchInBar
            focus: !root.searchInBar
            // From the first icon's left edge to the last icon's right edge
            // (icons, not their wider labels).
            Layout.alignment: Qt.AlignHCenter
            // Never narrower than a few tiles: with no apps the grid is empty.
            Layout.preferredWidth: Math.max(grid.width - (root.pitch - root.tileSize), 4 * root.pitch)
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

        // Recent apps and all apps scroll under the search.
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

            RowLayout {
                // Phone home: in line with Activity under it.
                x: root.feed ? 0 : grid.x
                width: root.feed ? body.width : grid.width
                visible: recentRow.visible
                SectionLabel {
                    objectName: "newTab.recentLabel"
                    Layout.fillWidth: true
                    text: qsTr("Recent apps")
                }
                // Phone home lists no grid of every app: Applications does.
                LogosLink {
                    objectName: "newTab.allApps"
                    visible: root.feed
                    text: qsTr("All apps")
                    underline: false
                    onActivated: root.openSystemApp("sys:applications")
                }
            }
            Flow {
                id: recentRow
                objectName: "newTab.recent"
                visible: root.query.length === 0 && root.recentApps.length > 0
                width: grid.width
                x: grid.x
                Repeater {
                    model: recentRow.visible ? root.recentApps : []
                    delegate: Tile {
                        required property var modelData
                        objectName: "newTab.recent." + modelData.key
                        app: modelData
                    }
                }
            }

            SectionLabel {
                objectName: "newTab.appsLabel"
                x: grid.x
                visible: recentRow.visible && !root.feed && root.shownApps.length > 0 && root.query.length === 0
                text: qsTr("All apps")
            }
        // With a query: one row per app that matches.
        Column {
            id: resultsColumn
            objectName: "newTab.results"
            visible: root.query.length > 0 && root.results.length > 0
            width: Math.min(body.width, 640)
            x: (body.width - width) / 2
            spacing: Theme.spacing.tiny

            SectionLabel {
                text: qsTr("Apps")
                bottomPadding: Theme.spacing.tiny
            }
            Repeater {
                id: resultsRepeater
                model: resultsColumn.visible ? root.results : []
                delegate: ResultRow {
                    required property var modelData
                    required property int index
                    objectName: "newTab.result." + modelData.key
                    width: resultsColumn.width
                    result: modelData
                    rowIndex: index
                }
            }
        }

        Flow {
            id: grid
            objectName: "newTab.grid"
            visible: !root.feed && root.query.length === 0
            // Whole columns only, centred under the search, so no ragged gap
            // is left on the right.
            readonly property int columns: Math.max(1, Math.floor(body.width / root.pitch))
            width: Math.min(columns, Math.max(1, root.shownApps.length)) * root.pitch
            x: (body.width - width) / 2
            spacing: 0

            Repeater {
                model: root.shownApps
                delegate: Tile {
                    required property var modelData
                    objectName: "newTab.app." + modelData.key
                    app: modelData
                }
            }
        }

        LogosText {
            visible: root.apps.length === 0 && root.query.length === 0 && !root.feed
            width: body.width
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("No apps yet. Find some in Applications.")
            color: Theme.palette.textSecondary
            font.pixelSize: Theme.typography.secondaryText
        }

        LogosText {
            visible: root.query.length > 0 && root.results.length === 0
            width: body.width
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Nothing matches “%1”.").arg(root.typed)
            color: Theme.palette.textSecondary
            font.pixelSize: Theme.typography.secondaryText
        }

        // Phone home: Activity under Recent apps; the page scrolls, not the list.
        ActivityFeed {
            objectName: "newTab.activity"
            visible: root.feed
            width: body.width
            entries: root.activity
            apps: root.apps
            scrolls: false
            onClearRequested: activityLog.clear()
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
                    label: row.result.title
                    source: row.result.icon || ""
                    fallbackColor: Theme.palette.surfaceRaised
                    insetArtwork: !row.result.fullBleed
                    interactive: false
                    tileSize: Theme.size.controlLarge
                }
            }
            LogosText {
                Layout.fillWidth: true
                textFormat: Text.StyledText
                text: Highlight.mark(row.result.title, root.typed, String(Theme.palette.primary))
                font.pixelSize: Theme.typography.primaryText
                elide: Text.ElideRight
            }
            LogosText {
                id: stateLabel
                visible: row.running
                Layout.rightMargin: Theme.spacing.small
                text: row.running ? qsTr("Running") : row.available ? qsTr("Install") : qsTr("Open")
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
            }
            LogosButton {
                visible: !row.running
                Layout.rightMargin: Theme.spacing.small
                focusPolicy: Qt.NoFocus
                text: stateLabel.text
                onClicked: root.activate(row.result)
            }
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
