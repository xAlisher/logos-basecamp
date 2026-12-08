import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Basecamp.Icons

// Basecamp's home (the New tab): search, Recent apps and all installed apps;
// the shell's own apps sit in a row at the bottom. Picking a tile asks the
// shell to turn the current New tab into that app. Activity is in the tab
// bar's Activity panel (ActivityPanel.qml).
// At phone width (searchInBar, set by the shell) the one bar at the bottom is
// the search (barQuery) and home shows Recent apps and Activity; typing shows
// the apps that match.
Rectangle {
    id: root

    signal openSystemApp(string key)
    signal launchApp(string name)

    function focusSearch() { search.forceActiveFocus() }
    function clearSearch() { search.text = "" }

    property bool searchInBar: false
    property string barQuery: ""
    readonly property string typed: searchInBar ? barQuery : search.text
    readonly property string query: typed.trim().toLowerCase()
    // Phone home with nothing typed: Recent apps and Activity, not every app.
    readonly property bool feed: searchInBar && query.length === 0
    readonly property int tileSize: 64
    readonly property int pitch: 112

    readonly property var systemApps: [
        { key: "sys:applications", name: qsTr("Applications"),    icon: BasecampIcons.dashboard },
        { key: "sys:settings",     name: qsTr("Settings"),        icon: BasecampIcons.settings },
        { key: "sys:packages",     name: qsTr("Package Manager"), icon: BasecampIcons.modules }
    ]
    readonly property var apps: {
        const list = (backend.launcherApps || []).slice()
        list.sort((a, b) => (a.displayName || a.name).localeCompare(b.displayName || b.name))
        return list
    }

    function matches(label) {
        return root.query.length === 0 || label.toLowerCase().indexOf(root.query) >= 0
    }
    readonly property var shownSystem: systemApps.filter(a => matches(a.name))
    readonly property var shownApps: apps.filter(a => matches(a.displayName || a.name))

    function openFirst() {
        if (shownApps.length > 0)
            root.launchApp(shownApps[0].name)
        else if (shownSystem.length > 0)
            root.openSystemApp(shownSystem[0].key)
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
            width: 1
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
    // (Activity), newest first, installed ones only, at most six.
    readonly property var recentApps: {
        const byName = {}
        for (const a of root.apps) byName[a.name] = a
        const out = []
        const seen = {}
        for (const r of (backend.recentlyClosedApps || [])) {
            if (byName[r.name] && !seen[r.name]) { out.push(byName[r.name]); seen[r.name] = true }
        }
        for (const e of root.activity) {
            if (e.kind === "installed" && byName[e.app] && !seen[e.app]) { out.push(byName[e.app]); seen[e.app] = true }
        }
        return out.slice(0, 6)
    }

    ColumnLayout {
        id: mainColumn
        anchors.top: parent.top
        anchors.topMargin: root.searchInBar ? Theme.spacing.large
                                            : Math.max(Theme.size.controlSmall, parent.height * 0.08)
        anchors.bottom: root.searchInBar ? parent.bottom : systemRow.top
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
        }

        // Recent apps and all apps scroll above the system row.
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
                x: grid.x
                width: grid.width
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
                    Layout.minimumHeight: Theme.size.touchTarget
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
                        objectName: "newTab.recent." + modelData.name
                        key: modelData.name
                        label: modelData.displayName || modelData.name
                        artwork: modelData.iconPath || ""
                        fullBleed: modelData.supportsFullBleedIcon === true
                        loading: (backend.loadingModules || []).indexOf(modelData.name) >= 0
                        onActivated: root.launchApp(modelData.name)
                    }
                }
            }

            SectionLabel {
                objectName: "newTab.appsLabel"
                x: grid.x
                visible: recentRow.visible && !root.feed && root.shownApps.length > 0
                text: qsTr("All apps")
            }
        Flow {
            id: grid
            objectName: "newTab.grid"
            visible: !root.feed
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
                    objectName: "newTab.app." + modelData.name
                    key: modelData.name
                    label: modelData.displayName || modelData.name
                    artwork: modelData.iconPath || ""
                    fullBleed: modelData.supportsFullBleedIcon === true
                    loading: (backend.loadingModules || []).indexOf(modelData.name) >= 0
                    onActivated: root.launchApp(modelData.name)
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
            visible: root.query.length > 0 && root.shownApps.length === 0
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

    component SectionLabel: LogosText {
        font.pixelSize: Theme.typography.secondaryText
        font.weight: Theme.typography.weightMedium
        color: Theme.palette.textSecondary
    }

    // The shell's own apps: small round buttons under a subtle divider,
    // pinned to the bottom and centred. Search still finds them by name.
    Column {
        id: systemRow
        objectName: "newTab.systemRow"
        visible: !root.searchInBar
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.spacing.xlarge * 1.5
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Theme.spacing.large

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(root.width - 96, 480)
            height: 1
            color: Theme.palette.borderHairline
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.spacing.large

            Repeater {
                model: root.systemApps
                delegate: AbstractButton {
                    id: sys
                    required property var modelData
                    objectName: "newTab." + modelData.key
                    readonly property bool matched: root.query.length === 0 || root.matches(modelData.name)
                    width: 40
                    height: 40
                    hoverEnabled: true
                    opacity: matched ? 1.0 : 0.35
                    onClicked: root.openSystemApp(modelData.key)
                    Accessible.name: modelData.name

                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: sys.pressed ? Theme.palette.accentOrange
                             : sys.hovered ? Theme.palette.backgroundTertiary
                             : Theme.palette.backgroundSecondary
                        border.color: sys.hovered ? Theme.palette.border : Theme.palette.borderHairline
                        border.width: 1
                        Behavior on color { ColorAnimation { duration: 120 } }

                        LogosIcon {
                            anchors.centerIn: parent
                            width: 18
                            height: 18
                            source: sys.modelData.icon
                            color: sys.pressed ? Theme.palette.accentForeground
                                 : sys.hovered ? Theme.palette.text : Theme.palette.textSecondary
                            brightness: 1.0
                        }
                    }

                    ToolTip.visible: sys.hovered
                    ToolTip.delay: 300
                    ToolTip.text: modelData.name
                }
            }
        }
    }

    component Tile: AbstractButton {
        id: tile

        property string key
        property string label
        property url glyph: ""
        property string artwork: ""
        property bool fullBleed: false
        property bool loading: false

        signal activated()

        width: root.pitch
        height: root.tileSize + 48
        hoverEnabled: true
        onClicked: tile.activated()

        Rectangle {
            anchors.fill: parent
            anchors.margins: 4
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

            Rectangle {
                anchors.fill: parent
                visible: tile.artwork.length === 0
                radius: Theme.spacing.radiusLarge
                color: tile.pressed ? Theme.palette.accentOrange : Theme.palette.surfaceRaised

                LogosIcon {
                    anchors.centerIn: parent
                    width: 30
                    height: 30
                    source: tile.glyph
                    color: tile.pressed ? Theme.palette.accentForeground : Theme.palette.text
                    brightness: 1.0
                }
            }

            LogosTile {
                anchors.centerIn: parent
                visible: tile.artwork.length > 0 && !tile.loading
                label: tile.key
                source: tile.artwork
                fallbackColor: Theme.palette.surfaceRaised
                insetArtwork: !tile.fullBleed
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
            anchors.topMargin: 8
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - 8
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: tile.label
            font.pixelSize: Theme.typography.secondaryText
            color: tile.hovered ? Theme.palette.text : Theme.palette.textSecondary
        }
    }
}
