import QtQuick
import QtQuick.Controls

import Logos.Theme
import Logos.Controls
import Basecamp.Icons

// The desktop layout's dock (src/DesktopArea.h): Home and the shell's own
// views, a separator, then the installed apps. A dot marks every app with a
// window, wider for the front one; an app that posted something not seen yet
// has a badge. Data in (`openKeys`, `activeKey`, `attentionKeys`, set by
// DesktopFrame), signals out (MainContainer opens what is asked for). The root
// is sized to its content, with room above the panel for the hover label.
Item {
    id: root

    // Window keys: a module name, "new:1" (Home) or "sys:applications" /
    // "sys:packages" / "sys:settings".
    property var openKeys: []
    property string activeKey: ""
    property var attentionKeys: []

    signal homeRequested()
    signal openSystemApp(string key)
    signal launchApp(string name)

    readonly property int tileSize: 48
    readonly property int pitch: 58
    readonly property int labelRoom: 34
    readonly property int panelHeight: 72

    readonly property var systemApps: [
        { key: "new:1",            name: qsTr("Basecamp"),        icon: BasecampIcons.logo },
        { key: "sys:applications", name: qsTr("Applications"),    icon: BasecampIcons.dashboard },
        { key: "sys:packages",     name: qsTr("Package Manager"), icon: BasecampIcons.modules },
        { key: "sys:settings",     name: qsTr("Settings"),        icon: BasecampIcons.settings }
    ]
    readonly property var apps: typeof backend !== "undefined" && backend ? (backend.launcherApps || []) : []

    width: panel.width
    height: labelRoom + panelHeight

    Rectangle {
        id: panel
        objectName: "dock.panel"
        anchors.bottom: parent.bottom
        width: row.width + 2 * Theme.spacing.medium
        height: root.panelHeight
        radius: Theme.spacing.radiusXlarge
        color: Theme.colors.getColor(Theme.palette.backgroundSecondary, 0.8)
        border.color: Theme.palette.borderHairline
        border.width: Theme.size.borderWidth

        Row {
            id: row
            anchors.centerIn: parent

            Repeater {
                model: root.systemApps
                delegate: DockItem {
                    required property var modelData
                    objectName: "dock." + modelData.key
                    key: modelData.key
                    label: modelData.name
                    glyph: modelData.icon
                    onActivated: modelData.key === "new:1" ? root.homeRequested()
                                                           : root.openSystemApp(modelData.key)
                }
            }

            Item {
                visible: root.apps.length > 0
                width: Theme.spacing.large
                height: root.tileSize
                Rectangle {
                    anchors.centerIn: parent
                    width: Theme.size.borderWidth
                    height: parent.height - Theme.spacing.small * 2
                    color: Theme.palette.border
                }
            }

            Repeater {
                model: root.apps
                delegate: DockItem {
                    required property var modelData
                    objectName: "dock.app." + modelData.name
                    key: modelData.name
                    label: modelData.displayName || modelData.name
                    isApp: true
                    artwork: modelData.iconPath || ""
                    fullBleed: modelData.supportsFullBleedIcon === true
                    loading: (backend.loadingModules || []).indexOf(modelData.name) >= 0
                    onActivated: root.launchApp(modelData.name)
                }
            }
        }
    }

    component DockItem: AbstractButton {
        id: item

        property string key
        property string label
        property url glyph: ""
        property bool isApp: false
        property string artwork: ""
        property bool fullBleed: false
        property bool loading: false

        readonly property bool open: root.openKeys.indexOf(key) >= 0
        readonly property bool front: root.activeKey === key
        readonly property bool attention: root.attentionKeys.indexOf(key) >= 0 && !front

        signal activated()

        width: root.pitch
        height: root.tileSize
        hoverEnabled: true
        Accessible.name: label
        // Above its neighbours, so the name label isn't drawn under them.
        z: hovered ? 10 : 0
        onClicked: item.activated()

        Item {
            id: lift
            width: root.tileSize
            height: root.tileSize
            anchors.horizontalCenter: parent.horizontalCenter
            y: item.hovered ? -Theme.spacing.tiny : 0
            Behavior on y { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

            // The shell's own views: a glyph on a surface tile.
            Rectangle {
                objectName: "dock.glyph." + item.key
                anchors.fill: parent
                visible: !item.isApp
                radius: Theme.spacing.radiusLarge
                color: item.pressed ? Theme.palette.primary : Theme.palette.surfaceRaised

                LogosIcon {
                    anchors.centerIn: parent
                    width: Theme.size.iconMedium
                    height: Theme.size.iconMedium
                    source: item.glyph
                    color: item.pressed ? Theme.palette.primaryForeground : Theme.palette.text
                }
            }

            // Installed apps: their own artwork, as on home, or the tile's
            // monogram when they ship none.
            LogosTile {
                objectName: "dock.tile." + item.key
                anchors.centerIn: parent
                visible: item.isApp && !item.loading
                label: item.label
                source: item.artwork
                fallbackColor: Theme.palette.surfaceRaised
                insetArtwork: !item.fullBleed
                interactive: false
                tileSize: root.tileSize
            }

            LogosSpinner {
                anchors.centerIn: parent
                running: item.loading
                visible: item.loading
            }

            // Posted something not seen yet.
            Rectangle {
                objectName: "dock.attention." + item.key
                visible: item.attention
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: -Theme.spacing.tiny
                width: Theme.spacing.medium
                height: width
                radius: width / 2
                color: Theme.palette.primary
                border.color: Theme.palette.backgroundSecondary
                border.width: Theme.size.borderWidth
            }
        }

        // Running dot; wider for the front window.
        Rectangle {
            objectName: "dock.dot." + item.key
            visible: item.open
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.bottom
            anchors.topMargin: Theme.spacing.tiny
            width: item.front ? Theme.spacing.medium : Theme.spacing.tiny
            height: Theme.spacing.tiny
            radius: height / 2
            color: Theme.palette.primary
            Behavior on width { NumberAnimation { duration: 120 } }
        }

        // Name above the tile while hovered, centred on it.
        Rectangle {
            visible: item.hovered
            x: (item.width - width) / 2
            y: lift.y - height - Theme.spacing.small
            width: nameText.implicitWidth + 2 * Theme.spacing.medium
            height: nameText.implicitHeight + Theme.spacing.small * 2
            radius: Theme.spacing.radiusSmall
            color: Theme.palette.backgroundElevated
            border.color: Theme.palette.border

            LogosText {
                id: nameText
                anchors.centerIn: parent
                text: item.label
                font.pixelSize: Theme.typography.secondaryText
                color: Theme.palette.text
            }
        }
    }
}
