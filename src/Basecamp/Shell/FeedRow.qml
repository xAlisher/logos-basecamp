import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons
import Basecamp.Icons

// One row of the feed (AppFeed): what an app published or posted, or one of
// Basecamp's own events. Who it came from leads the row, from Basecamp's
// fields only (🛡️ G1): the app's tile and name for an app's row, Basecamp's
// mark and "Basecamp" for the host's. An app's text is plain, never markup.
//   row       a feed row (app/HomeFeed.h, or Feed.hostRows)
//   source    { label, icon, fullBleed } (Feed.sourceOf)
//   isNew     a dot on the tile: new since the person last looked
//   timeText  "5 min ago"
//   dismissText  what ✕ on a notification says: "Dismiss" on a pinned one (it
//             is done and moves down into the feed), "Remove" on a feed row (it goes)
//   actionText  its action's verb ("Claim"); "" for none. The button opens
//             the app, like a click on the row; Basecamp runs nothing itself
Rectangle {
    id: root

    property var row: ({})
    property var source: ({})
    property bool isNew: false
    property string timeText: ""
    property string dismissText: qsTr("Remove")
    property string actionText: ""

    // A click: open the app (the view decides). Not for Basecamp's rows.
    signal activated()
    // ✕ on an app's notification (dismissText says what it does).
    signal dismissed()
    // The action button: open the app to do it.
    signal actionTriggered()

    readonly property bool fromBasecamp: row.source === "basecamp"
    readonly property bool notification: row.source === "notification"
    readonly property string sourceLabel: fromBasecamp ? qsTr("Basecamp") : (source.label || row.app || "")

    implicitHeight: Math.max(content.implicitHeight + Theme.spacing.medium * 2,
                             Theme.touch ? Theme.size.touchTarget : 0)
    radius: Theme.spacing.radiusLarge
    color: hover.hovered && !fromBasecamp ? Theme.palette.backgroundTertiary : Theme.palette.backgroundSecondary

    Accessible.role: fromBasecamp ? Accessible.StaticText : Accessible.Button
    Accessible.name: root.sourceLabel + ": " + (root.row.title || "") + (root.isNew ? ", " + qsTr("new") : "")

    border.width: root.activeFocus ? Theme.size.focusWidth : 0
    border.color: Theme.palette.focus
    // A keyboard stop: Tab reaches it, Enter opens it, Delete is ✕ on a notification.
    activeFocusOnTab: !root.fromBasecamp
    Keys.onReturnPressed: root.activated()
    Keys.onEnterPressed: root.activated()
    Keys.onDeletePressed: if (root.notification) root.dismissed()

    HoverHandler { id: hover; enabled: !root.fromBasecamp; cursorShape: Qt.PointingHandCursor }
    TapHandler { enabled: !root.fromBasecamp; onTapped: root.activated() }

    RowLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.margins: Theme.spacing.medium
        spacing: Theme.spacing.small

        Item {
            Layout.alignment: Qt.AlignTop
            implicitWidth: Theme.size.controlSmall
            implicitHeight: Theme.size.controlSmall

            // Basecamp's own: its mark on a plate, never an app's tile.
            Rectangle {
                objectName: root.objectName + ".basecampMark"
                anchors.fill: parent
                visible: root.fromBasecamp
                radius: Theme.spacing.radiusMedium
                color: Theme.palette.surfaceRaised
                LogosIcon {
                    anchors.centerIn: parent
                    width: Theme.size.iconSmall
                    height: Theme.size.iconSmall
                    source: BasecampIcons.logo
                    color: Theme.palette.text
                }
            }
            LogosTile {
                anchors.centerIn: parent
                visible: !root.fromBasecamp
                label: root.sourceLabel
                source: root.source.icon || root.row.icon || ""
                insetArtwork: !(root.source.fullBleed === true || root.row.iconFullBleed === true)
                fallbackColor: Theme.palette.surfaceRaised
                tileSize: Theme.size.controlSmall
                interactive: false
            }
            Rectangle {
                objectName: root.objectName + ".new"
                visible: root.isNew
                width: 10
                height: 10
                radius: 5
                x: parent.width - width / 2 - 1
                y: -height / 2 + 1
                color: Theme.palette.primary
                border.width: 2
                border.color: root.color
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            LogosText {
                objectName: root.objectName + ".source"
                Layout.fillWidth: true
                Layout.minimumWidth: 40
                text: root.sourceLabel
                textFormat: Text.PlainText
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                font.weight: root.fromBasecamp ? Theme.typography.weightMedium : Theme.typography.weightRegular
                elide: Text.ElideRight
            }
            LogosText {
                objectName: root.objectName + ".title"
                Layout.fillWidth: true
                text: root.row.title || ""
                textFormat: Text.PlainText
                color: Theme.palette.text
                font.pixelSize: Theme.typography.primaryText
                font.weight: Theme.typography.weightMedium
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            LogosText {
                Layout.fillWidth: true
                visible: (root.row.subtitle || "") !== ""
                text: root.row.subtitle || ""
                textFormat: Text.PlainText
                color: Theme.palette.textSecondary
                // The same size as the title: one text, the weight tells them apart.
                font.pixelSize: Theme.typography.primaryText
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            // The action, under the text: small and secondary, so the row
            // stays a row (Basecamp opens the app to do it).
            LogosButton {
                objectName: root.objectName + ".action"
                visible: root.actionText !== ""
                Layout.topMargin: Theme.spacing.small
                compact: true
                text: root.actionText
                onClicked: root.actionTriggered()
            }
        }

        // ✕ in the top-right corner (its glyph on the card's padding, the
        // button's touch area reaching past it), the time under it.
        ColumnLayout {
            Layout.alignment: Qt.AlignTop
            spacing: 0
            LogosIconButton {
                objectName: root.objectName + ".dismiss"
                visible: root.notification
                Layout.alignment: Qt.AlignRight
                Layout.rightMargin: -(implicitWidth - iconSize) / 2
                Layout.topMargin: -(implicitHeight - iconSize) / 2
                Layout.bottomMargin: -(implicitHeight - iconSize) / 2 + Theme.spacing.tiny
                iconSource: LogosIcons.close
                // Brightens on hover, as the tabs' ✕ does.
                iconColor: isActive ? Theme.palette.text : Theme.palette.textTertiary
                flat: true
                Accessible.name: root.dismissText
                onClicked: root.dismissed()
            }
            LogosText {
                visible: root.timeText !== ""
                Layout.alignment: Qt.AlignRight
                text: root.timeText
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
            }
        }
    }
}
