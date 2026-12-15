import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons
import Basecamp.Icons

// One notification: its sender (icon and name, from Basecamp, never from the
// app's text; Basecamp's own notices show Basecamp's mark), the title and
// body as plain text, when, the action's button if it has one, and a close
// button. A click anywhere else opens the sender.
//   notification  { id, app, title, body, level, icon, time, read }; app ""
//                 is Basecamp itself
//   sender        the sender's launcherApps entry (displayName, iconPath)
//   actionText    the action's verb ("Claim", "Manage"); "" for none
Rectangle {
    id: root

    property var notification: ({})
    property var sender: ({})
    property string timeText: ""
    // A toast: raised over the page; in the list: a row on the panel.
    property bool raised: false
    property string actionText: ""

    signal activated()
    signal dismissed()
    signal actionTriggered()

    readonly property bool fromBasecamp: (notification.app || "") === ""
    readonly property string senderName: fromBasecamp ? "Basecamp"
                                        : (sender.displayName || notification.senderName || notification.app || "")

    readonly property bool hovered: hover.hovered
    readonly property bool loud: notification.level === "warning" || notification.level === "error"

    implicitHeight: row.implicitHeight + Theme.spacing.medium * 2
    radius: Theme.spacing.radiusLarge
    color: hover.hovered ? Theme.palette.backgroundTertiary : Theme.palette.backgroundSecondary
    border.width: root.raised ? Theme.size.borderWidth : 0
    border.color: Theme.palette.border

    Accessible.role: Accessible.Button
    Accessible.name: root.senderName + ": " + root.notification.title

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.activated() }

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: Theme.spacing.medium
        spacing: Theme.spacing.small

        // Basecamp's own: its mark on a plate, never an app's tile.
        Rectangle {
            objectName: root.objectName + ".basecampMark"
            visible: root.fromBasecamp
            Layout.alignment: Qt.AlignTop
            implicitWidth: Theme.size.controlSmall
            implicitHeight: Theme.size.controlSmall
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
            visible: !root.fromBasecamp
            Layout.alignment: Qt.AlignTop
            label: root.senderName
            source: root.sender.iconPath || root.notification.icon || ""
            insetArtwork: root.sender.supportsFullBleedIcon !== true
            fallbackColor: Theme.palette.surfaceRaised
            tileSize: Theme.size.controlSmall
            interactive: false
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            LogosText {
                Layout.fillWidth: true
                text: root.senderName
                textFormat: Text.PlainText
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                elide: Text.ElideRight
            }
            LogosText {
                Layout.fillWidth: true
                text: root.notification.title || ""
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
                visible: (root.notification.body || "") !== ""
                text: root.notification.body || ""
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
                Layout.alignment: Qt.AlignRight
                Layout.rightMargin: -(implicitWidth - iconSize) / 2
                Layout.topMargin: -(implicitHeight - iconSize) / 2
                Layout.bottomMargin: -(implicitHeight - iconSize) / 2 + Theme.spacing.tiny
                iconSource: LogosIcons.close
                // Brightens on hover, as the tabs' ✕ does.
                iconColor: isActive ? Theme.palette.text : Theme.palette.textTertiary
                flat: true
                Accessible.name: qsTr("Dismiss")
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
