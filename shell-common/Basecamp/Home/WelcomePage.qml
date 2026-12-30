import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons
import Logos.Layouts

import Basecamp.Common
import Basecamp.Backend 1.0

// Home's page, on Home's part of Basecamp's API (HomeService), which each
// shell hands it: it shows what that holds and asks it for everything.
Item {
    id: root

    required property var home

    // Set by a shell with no launcher of its own (Legacy's is its sidebar):
    // the page then has what a launcher has, every installed app and Settings.
    property bool launcher: false

    // The theme's picture, set by the shell (ShellPicture); "" for none.
    property url picture: ""

    function clearSearch() {
        searchField.text = ""
        d.typeFilter = ""
    }

    // `sequence`, not `sequences`: Qt 6.9's nativeText reads only `sequence`.
    Shortcut {
        id: searchShortcut
        objectName: "welcomePage.searchShortcut"
        sequence: "Ctrl+K"
        context: Qt.WindowShortcut
        enabled: root.visible && root.catalogAvailable
        onActivated: searchField.forceActiveFocus()
    }

    QtObject {
        id: d
        readonly property int maxRecent: 5
        readonly property var recentApps: (root.home.recentlyClosedApps || []).slice(0, maxRecent)
        // By the name each shows; the service has them by module name.
        readonly property var allApps: !root.launcher ? []
            : (root.home.installedApps || []).slice().sort((a, b) =>
                // Small letters: with no language set, capitals would go first.
                shownName(a).toLowerCase().localeCompare(shownName(b).toLowerCase()))
        function shownName(app) { return app.displayName || app.name }

        // Tab also goes to what is scrolled out of sight: the page follows it.
        readonly property Item keyboardAt: {
            const item = root.Window.activeFocusItem
            return item && item.visualFocus === true ? item : null
        }
        onKeyboardAtChanged: Theme.scrollIntoView(keyboardAt, scroller)

        readonly property int columnWidth: 992
        readonly property bool phone: Theme.windowClass(root.width) === "phone"
        readonly property int sectionSpacing: phone ? Theme.spacing.xlarge : 48
        readonly property int cardGap: 24
        readonly property int greetingSize: Theme.typography.displayText
        // Depends only on the window, so typing never moves the page.
        readonly property int topMargin: phone ? Theme.spacing.xlarge
                                               : Math.round(Math.max(Theme.spacing.xxlarge, root.height * 0.12))
        readonly property int sectionGap: phone ? Theme.spacing.large : 42
        readonly property real cardScale: Theme.typography.panelTitleText / 24
        readonly property int tileSize: 80
        readonly property int labelHeight: Math.ceil(2 * labelMetrics.height)
        readonly property int tilePitch: Theme.tileWidth(column.width)
        readonly property int cellHeight: tileSize + Theme.spacing.medium + labelHeight
        readonly property int resultTileSize: tileSize
        readonly property int resultCellWidth: resultTileSize
        readonly property int resultCellHeight: resultTileSize + Theme.spacing.medium + labelHeight
        readonly property int resultGap: Theme.spacing.xxlarge
        readonly property int rowIconSize: 24
        readonly property int resultCapacity:
            Math.max(1, Math.floor((column.width - rowIconSize)
                                   / (resultCellWidth + resultGap)))

        // ─── Search ───
        property string typeFilter: ""
        readonly property string query: searchField.text.trim()
        readonly property bool searching: query.length > 0

        // Results come from the catalog, which is fetched the first time
        // something needs it: the first query here, unless something else was.
        onSearchingChanged: if (searching) root.home.refreshCatalog()
        readonly property bool catalogLoading: root.home.catalogLoading
        // A model per query: its rows follow the catalog while shown.
        readonly property var appResults: searching ? root.home.search(query, "app") : null
        readonly property var packageResults: searching ? root.home.search(query, "package") : null
        readonly property bool noMatches:
            (typeFilter !== "package" ? appsRow.matches : 0)
            + (typeFilter !== "app" ? packagesRow.matches : 0) === 0

        readonly property int greetingToSearch: phone ? Theme.spacing.xlarge : 40
        readonly property int searchFieldHeight: 54
        readonly property int filterButtonSize: 50
        readonly property int filterIconSize: 28
    }

    FontMetrics {
        id: labelMetrics
        font.pixelSize: Theme.typography.secondaryText
    }

    implicitWidth: 1000

    // Without the catalogue there is nothing to search or discover; beside a
    // launcher, this tab then only shows when every app tab is closed.
    readonly property bool catalogAvailable: root.home.catalogAvailable !== false

    // The page: the theme's background, gradient and picture.
    LogosSurface {
        objectName: "welcomePage.page"
        anchors.fill: parent
        slot: "background"
        color: Theme.palette.background
        picture: root.picture
    }

    EmptyView {
        objectName: "welcomePage.noApps"
        anchors.fill: parent
        visible: !root.catalogAvailable && !root.launcher
        title: qsTr("No app open")
        subtitle: qsTr("Open one from the sidebar.")
    }

    LogosScrollView {
        id: scroller
        objectName: "welcomePage.scroller"

        anchors.fill: parent
        visible: root.catalogAvailable || root.launcher
        contentHeight: column.implicitHeight + d.topMargin + Theme.spacing.xxlarge

        Item {
            width: scroller.availableWidth
            height: Math.max(scroller.availableHeight, scroller.contentHeight)

            // Anchored to the top, not centred: the results below the search
            // change height while typing, and centring made the page jump.
            ColumnLayout {
                id: column

                anchors.top: parent.top
                anchors.topMargin: d.topMargin
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(d.columnWidth,
                                scroller.availableWidth - 2 * Theme.pageMargin(scroller.availableWidth))
                spacing: d.sectionSpacing

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: d.greetingToSearch

                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.spacing.medium

                        LogosText {
                            id: greeting
                            objectName: "welcomePage.greeting"
                            width: Math.min(implicitWidth, parent.width)
                            font.pixelSize: d.greetingSize
                            color: Theme.palette.textSecondary
                            wrapMode: Text.Wrap
                            text: qsTr("Welcome to Basecamp")
                        }

                        Item {
                            width: alphaBadge.width
                            height: greeting.contentHeight / Math.max(1, greeting.lineCount)

                            LogosBadge {
                                id: alphaBadge
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("ALPHA")
                                color: Theme.palette.accentOrange
                                backgroundColor: "transparent"
                                radius: Theme.spacing.radiusPill
                                horizontalPadding: 6
                                verticalPadding: 2

                                Binding {
                                    target: alphaBadge.labelItem
                                    property: "font.pixelSize"
                                    value: Theme.typography.badgeText
                                }
                            }
                        }
                    }

                    RowLayout {
                        objectName: "welcomePage.searchRow"
                        // Settings alone, without the search, goes to the end.
                        Layout.fillWidth: root.catalogAvailable
                        Layout.alignment: Qt.AlignRight
                        spacing: Theme.spacing.xlarge

                        LogosSearchBar {
                            id: searchField

                            objectName: "welcomePage.search"
                            visible: root.catalogAvailable
                            focus: true
                            Layout.fillWidth: true
                            Layout.preferredHeight: d.searchFieldHeight
                            Layout.maximumHeight: d.searchFieldHeight
                            placeholderText: qsTr("Search...")
                            shortcutHint: searchShortcut.nativeText
                        }

                        // Filters narrow the results, so they only show while
                        // there is input; idle, the cards below cover both.
                        FilterChip {
                            objectName: "welcomePage.filterApps"
                            visible: d.searching
                            iconSource: LogosIcons.dashboard
                            filterValue: "app"
                            Accessible.name: qsTr("Filter to applications")
                        }

                        FilterChip {
                            objectName: "welcomePage.filterPackages"
                            visible: d.searching
                            iconSource: LogosIcons.modules
                            filterValue: "package"
                            Accessible.name: qsTr("Filter to packages")
                        }

                        LogosIconButton {
                            id: settingsButton
                            objectName: "welcomePage.settings"
                            visible: root.launcher && !d.searching
                            size: d.filterButtonSize
                            iconSize: d.filterIconSize
                            iconSource: LogosIcons.settings
                            Accessible.name: qsTr("Settings")
                            onClicked: root.home.openSettings()

                            LogosToolTip {
                                text: qsTr("Settings")
                                placement: LogosToolTip.Bottom
                                visible: settingsButton.hovered
                            }
                        }
                    }
                }

                // Side by side while both keep their width, else one above the other.
                LogosCardGrid {
                    objectName: "welcomePage.actions"
                    Layout.fillWidth: true
                    visible: !d.searching && root.catalogAvailable
                    minimumCellWidth: 300
                    spacing: d.cardGap

                    ActionCard {
                        objectName: "welcomePage.discoverApplications"
                        scaleFactor: d.cardScale
                        verb: qsTr("Discover")
                        noun: qsTr("Applications")
                        iconSource: LogosIcons.dashboard
                        onClicked: root.home.discoverApps()
                    }

                    ActionCard {
                        objectName: "welcomePage.managePackages"
                        scaleFactor: d.cardScale
                        verb: qsTr("Manage")
                        noun: qsTr("Packages")
                        iconSource: LogosIcons.modules
                        onClicked: root.home.managePackages()
                    }
                }

                WelcomeBlock {
                    objectName: "welcomePage.welcome"
                    Layout.fillWidth: true
                    spacing: d.sectionGap
                    tileGap: d.cardGap
                    visible: root.launcher && root.home.welcomeClosed === false && !d.searching && hasTiles
                    installedApps: root.home.installedApps || []
                    installedAppsKnown: root.home.installedAppsKnown === true
                    catalogAvailable: root.catalogAvailable
                    onOpenRequested: (app) => root.home.reopenApp(app)
                    onGetRequested: (app) => root.home.installApp(app, "")
                    onBrowseRequested: root.home.discoverApps()
                    onCloseRequested: root.home.closeWelcome()
                }

                ColumnLayout {
                    objectName: "welcomePage.recentlyClosed"
                    Layout.fillWidth: true
                    spacing: d.sectionGap
                    visible: !d.searching && d.recentApps.length > 0

                    SectionTitle { text: qsTr("Recently Closed") }

                    AppTiles {
                        objectName: "welcomePage.recentApps"
                        tileName: "welcomePage.recent."
                        apps: d.recentApps
                    }
                }

                ColumnLayout {
                    objectName: "welcomePage.allApps"
                    Layout.fillWidth: true
                    spacing: d.sectionGap
                    visible: !d.searching && d.allApps.length > 0

                    SectionTitle { text: qsTr("All Apps") }

                    AppTiles {
                        tileName: "welcomePage.app."
                        apps: d.allApps
                    }
                }

                // Results occupy the same slot as the apps above — only one is ever
                // visible. With no filter both groups show; a chip narrows to one.
                ColumnLayout {
                    objectName: "welcomePage.searchResults"
                    Layout.fillWidth: true
                    spacing: d.sectionGap
                    visible: d.searching

                    // No heading: each row's leading icon says which kind it is,
                    // which also buys the vertical room for a second row.
                    ResultRow {
                        id: appsRow
                        objectName: "welcomePage.results.apps"
                        iconSource: LogosIcons.dashboard
                        results: d.appResults
                        active: d.typeFilter === "" || d.typeFilter === "app"

                        onActivated: (name, repo) => root.home.openApp(name, repo)
                        onShowAll: root.home.showAllResults("app", d.query)
                    }

                    ResultRow {
                        id: packagesRow
                        objectName: "welcomePage.results.packages"
                        iconSource: LogosIcons.modules
                        results: d.packageResults
                        active: d.typeFilter === "" || d.typeFilter === "package"

                        onActivated: (name, repo, status) =>
                            status === InstallStatus.NotInstalled
                                ? root.home.installPackage(name, repo)
                                : root.home.showPackage(name, repo)
                        onShowAll: root.home.showAllResults("package", d.query)
                    }

                    LogosText {
                        objectName: "welcomePage.noResults"
                        Layout.fillWidth: true
                        visible: d.noMatches && !d.catalogLoading
                        text: qsTr("No results for \u201C%1\u201D").arg(d.query)
                        font.pixelSize: Theme.typography.secondaryText
                        color: Theme.palette.textTertiary
                    }

                    LogosText {
                        objectName: "welcomePage.searchingCatalog"
                        Layout.fillWidth: true
                        visible: d.noMatches && d.catalogLoading
                        text: qsTr("Searching the catalog\u2026")
                        font.pixelSize: Theme.typography.secondaryText
                        color: Theme.palette.textTertiary
                    }
                }
            }
        }
    }

    component SectionTitle: LogosText {
        Layout.fillWidth: true
        font.pixelSize: Theme.typography.panelTitleText
        color: Theme.palette.textSecondary
    }

    // Installed apps (the service's rows) as a launcher's tiles, on as many
    // rows as they need.
    component AppTiles: Grid {
        id: appTiles

        property string tileName: ""   // the tiles' objectName, before the app's name
        property var apps: []

        Layout.fillWidth: true
        columns: Math.max(1, Math.floor((width + columnSpacing) / d.tilePitch))
        columnSpacing: d.tilePitch - d.tileSize
        rowSpacing: Theme.spacing.large

        onAppsChanged: follow()
        Component.onCompleted: follow()

        // The apps by name, changed only where they did: the other tiles stay,
        // with the keyboard or a finger on them.
        function follow() {
            const names = appTiles.apps.map(app => app.name)
            for (let i = 0; i < names.length; ++i) {
                let from = i
                while (from < tiles.count && tiles.get(from).name !== names[i]) ++from
                if (from === tiles.count) tiles.insert(i, { name: names[i] })
                else if (from > i) tiles.move(from, i, 1)
            }
            if (tiles.count > names.length) tiles.remove(names.length, tiles.count - names.length)
        }

        ListModel { id: tiles }

        Repeater {
            model: tiles

            delegate: AppGridDelegate {
                id: appTile

                required property string name
                readonly property var app: appTiles.apps.find(app => app.name === appTile.name) || ({})

                objectName: appTiles.tileName + appTile.name
                width: d.tileSize
                height: d.cellHeight
                tileSize: d.tileSize
                labelSize: Theme.typography.secondaryText
                focusPolicy: Qt.TabFocus   // a list's delegate takes none

                appData: ({
                    name: appTile.name,
                    displayName: appTile.app.displayName || appTile.name,
                    iconUrl: appTile.app.iconPath || "",
                    supportsFullBleedIcon: appTile.app.supportsFullBleedIcon === true,
                    isInstalled: true,
                    installStatus: InstallStatus.Installed,
                    repositoryUrl: "",
                    installType: ""
                })

                // Not openApp: it reads the catalogue first, and an installed
                // app opens without it.
                onAppClicked: (name) => root.home.reopenApp(name)
            }
        }
    }

    component FilterChip: LogosAbstractButton {
        id: chip

        property url iconSource
        property string filterValue: ""
        readonly property bool active: d.typeFilter === chip.filterValue

        implicitWidth: d.filterButtonSize
        implicitHeight: d.filterButtonSize

        onClicked: d.typeFilter = chip.active ? "" : chip.filterValue

        background: Rectangle {
            radius: width / 2
            color: chip.active     ? Theme.palette.accentOrange
                 : chip.isActive   ? Theme.palette.surfaceInteractiveHover
                                   : Theme.palette.surface
        }

        contentItem: Item {
            LogosIcon {
                anchors.centerIn: parent
                width: d.filterIconSize
                height: d.filterIconSize
                source: chip.iconSource
                color: chip.active ? Theme.palette.backgroundBlack
                                   : Theme.palette.textTertiary
            }
        }
    }

    component ResultRow: RowLayout {
        id: row

        property url iconSource
        property var results: null
        property bool active: true

        signal activated(string moduleName, string repositoryUrl, int installStatus)
        signal showAll()

        readonly property int matches: tiles.count
        readonly property int slots:
            row.matches > d.resultCapacity ? Math.max(1, d.resultCapacity - 1)
                                           : d.resultCapacity
        readonly property int overflow: Math.max(0, row.matches - row.slots)

        Layout.fillWidth: true
        spacing: d.resultGap
        visible: row.active && row.matches > 0

        LogosIcon {
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: (d.resultTileSize - d.rowIconSize) / 2
            width: d.rowIconSize
            height: d.rowIconSize
            source: row.iconSource
            color: Theme.palette.textTertiary
        }

        // A list, not a Repeater: each query is a new model, and a list
        // makes only the tiles that fit, not one per match.
        ListView {
            id: tiles

            readonly property int shown: Math.min(count, row.slots)

            Layout.preferredWidth: shown * d.resultCellWidth
                                   + Math.max(0, shown - 1) * d.resultGap
            Layout.preferredHeight: d.resultCellHeight
            orientation: ListView.Horizontal
            spacing: d.resultGap
            interactive: false
            cacheBuffer: 0
            model: row.results

            delegate: AppGridDelegate {
                width: d.resultCellWidth
                height: d.resultCellHeight
                tileSize: d.resultTileSize
                labelSize: Theme.typography.secondaryText
                appData: model

                onAppClicked:         (name, repo) => row.activated(name, repo,
                                                                     model.installStatus)
            }
        }

        LogosAbstractButton {
            id: moreChip
            objectName: "welcomePage.showAll"

            visible: row.overflow > 0
            implicitWidth: d.resultCellWidth
            implicitHeight: d.resultCellHeight
            Accessible.name: qsTr("Show all results")
            onClicked: row.showAll()

            background: Item {
                Rectangle {
                    width: d.resultTileSize
                    height: d.resultTileSize
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    radius: Theme.spacing.radiusXlarge
                    color: moreChip.isActive ? Theme.palette.surfaceInteractiveHover
                                             : Theme.palette.surface

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: Theme.spacing.tiny

                        LogosIcon {
                            Layout.alignment: Qt.AlignHCenter
                            width: d.rowIconSize
                            height: d.rowIconSize
                            source: row.iconSource
                            color: Theme.palette.textTertiary
                        }

                        LogosText {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("+%1").arg(row.overflow)
                            font.pixelSize: Theme.typography.secondaryText
                            color: Theme.palette.textSecondary
                        }
                    }
                }
            }
        }

        Item { Layout.fillWidth: true }
    }

    component ActionCard: LogosAbstractButton {
        id: card

        property string verb: ""
        property string noun: ""
        property url iconSource
        property real scaleFactor: 1.0

        readonly property int chipSize: Math.round(90 * card.scaleFactor)
        readonly property int iconSize: Math.round(50 * card.scaleFactor)
        readonly property int labelSize: Math.round(20 * card.scaleFactor)
        readonly property int contentGap: Math.round(33 * card.scaleFactor)

        Accessible.name: card.verb + " " + card.noun

        implicitWidth: Math.round(300 * card.scaleFactor)
        implicitHeight: Math.round(136 * card.scaleFactor)

        leftPadding: Math.round(28 * card.scaleFactor)
        rightPadding: card.leftPadding
        topPadding: Math.round(23 * card.scaleFactor)
        bottomPadding: card.topPadding

        background: Rectangle {
            radius: Math.round(24 * card.scaleFactor)
            color: card.isActive ? Theme.palette.surfaceInteractiveHover
                                 : Theme.palette.backgroundSecondary
        }

        contentItem: RowLayout {
            spacing: card.contentGap

            Rectangle {
                Layout.preferredWidth: card.chipSize
                Layout.preferredHeight: card.chipSize
                Layout.alignment: Qt.AlignVCenter
                radius: width / 2
                // Hover matches the sidebar's circle buttons: accent fill, dark glyph.
                color: card.isActive ? Theme.palette.accentOrange : Theme.palette.surface

                LogosIcon {
                    anchors.centerIn: parent
                    width: card.iconSize
                    height: card.iconSize
                    source: card.iconSource
                    color: card.isActive ? Theme.palette.backgroundBlack
                                         : Theme.palette.textTertiary
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                LogosText {
                    Layout.fillWidth: true
                    text: card.verb
                    font.pixelSize: card.labelSize
                    color: Theme.palette.textTertiary
                    elide: Text.ElideRight
                }

                LogosText {
                    Layout.fillWidth: true
                    text: card.noun
                    font.pixelSize: card.labelSize
                    font.weight: Theme.typography.weightBold
                    color: Theme.palette.text
                    elide: Text.ElideRight
                }
            }
        }
    }
}
