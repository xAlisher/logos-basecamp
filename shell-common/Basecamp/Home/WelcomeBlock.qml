import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons
import Logos.Layouts

// First things to do with Basecamp, for someone new to it, until they close
// it. A tile's button says what a click does: Open for an installed app, Get
// for one App Manager then shows, to install; nothing until Basecamp knows
// which it is.
ColumnLayout {
    id: root

    // The home service's rows, and whether an app they lack is not installed.
    property var installedApps: []
    property bool installedAppsKnown: false
    // Without one, only installed apps have a tile.
    property bool catalogAvailable: false
    // Between the tiles.
    property alias tileGap: grid.spacing

    readonly property bool hasTiles: node.offered || chat.offered || files.offered || browse.offered

    signal openRequested(string app)
    signal getRequested(string app)
    signal browseRequested()
    signal closeRequested()

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacing.medium

        LogosText {
            Layout.fillWidth: true
            text: qsTr("Get started")
            font.pixelSize: Theme.typography.panelTitleText
            color: Theme.palette.textSecondary
            elide: Text.ElideRight
        }

        LogosIconButton {
            id: closeButton
            objectName: "welcomePage.welcome.close"
            // Its target is taller than the title, whose line it sits on.
            Layout.topMargin: -Theme.spacing.small
            Layout.bottomMargin: -Theme.spacing.small
            size: Theme.size.touchTarget
            flat: !isActive   // flat, it shows no keyboard focus
            iconSource: LogosIcons.close
            Accessible.name: qsTr("Close Get started")
            onClicked: root.closeRequested()

            LogosToolTip {
                text: qsTr("Close")
                visible: closeButton.hovered
            }
        }
    }

    LogosCardGrid {
        id: grid
        Layout.fillWidth: true
        minimumCellWidth: 300

        Tile {
            id: node
            objectName: "welcomePage.welcome.node"
            app: "blockchain_ui"
            title: qsTr("Run a node")
            text: qsTr("Join the Logos network with your own node.")
        }

        Tile {
            id: chat
            objectName: "welcomePage.welcome.chat"
            app: "chat_ui"
            title: qsTr("Chat privately")
            text: qsTr("Encrypted one-to-one chat, peer to peer.")
        }

        Tile {
            id: files
            objectName: "welcomePage.welcome.files"
            app: "storage_ui"
            title: qsTr("Keep files")
            text: qsTr("Store and share files, peer to peer.")
        }

        Tile {
            id: browse
            objectName: "welcomePage.welcome.apps"
            title: qsTr("Browse apps")
            text: qsTr("See what else you can install.")
        }
    }

    component Tile: LogosFrame {
        id: tile

        property string app: ""   // its module; none for Browse apps
        property string title: ""
        property string text: ""

        readonly property bool installed: tile.app !== "" && root.installedApps.some(row => row.name === tile.app)
        readonly property bool offered: root.catalogAvailable || tile.installed
        // Whether a click's outcome is known.
        readonly property bool known: tile.app === "" || tile.installed || root.installedAppsKnown

        visible: tile.offered

        contentItem: LogosItemLayout {
            spacing: Theme.spacing.large

            ColumnLayout {
                spacing: Theme.spacing.tiny

                LogosText {
                    Layout.fillWidth: true
                    text: tile.title
                    font.weight: Theme.typography.weightMedium
                    wrapMode: Text.Wrap
                }

                LogosText {
                    Layout.fillWidth: true
                    text: tile.text
                    font.pixelSize: Theme.typography.secondaryText
                    color: Theme.palette.textSecondary
                    wrapMode: Text.Wrap
                }
            }

            trailing: LogosButton {
                objectName: tile.objectName + ".button"
                text: tile.app === "" ? qsTr("Browse") : tile.installed ? qsTr("Open") : qsTr("Get")
                Accessible.name: text + ": " + tile.title
                Accessible.ignored: !tile.known
                // Keeps its room, so nothing moves once it can say.
                enabled: tile.known
                opacity: tile.known ? 1 : 0
                onClicked: {
                    if (tile.app === "") root.browseRequested()
                    else if (tile.installed) root.openRequested(tile.app)
                    else root.getRequested(tile.app)
                }
            }
        }
    }
}
