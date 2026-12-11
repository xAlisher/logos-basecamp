import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons

// One notification an app posted: its sender (icon and name, from Basecamp,
// never from the app's text), the title and body as plain text, when, and a
// close button. A click anywhere else opens the sender.
//   notification  { id, app, title, body, level, icon, time, read }
//   sender        the sender's launcherApps entry (displayName, iconPath)
Rectangle {
    id: root

    property var notification: ({})
    property var sender: ({})
    property string timeText: ""
    // A toast: raised over the page; in the list: a row on the panel.
    property bool raised: false

    signal activated()
    signal dismissed()

    readonly property bool hovered: hover.hovered
    readonly property bool loud: notification.level === "warning" || notification.level === "error"

    implicitHeight: row.implicitHeight + Theme.spacing.medium * 2
    radius: Theme.spacing.radiusLarge
    color: hover.hovered ? Theme.palette.backgroundTertiary : Theme.palette.backgroundSecondary
    border.width: root.raised ? Theme.size.borderWidth : 0
    border.color: Theme.palette.border

    Accessible.role: Accessible.Button
    Accessible.name: (root.sender.displayName || root.notification.app) + ": " + root.notification.title

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.activated() }

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: Theme.spacing.medium
        spacing: Theme.spacing.small

        LogosTile {
            Layout.alignment: Qt.AlignTop
            label: root.sender.displayName || root.notification.app || ""
            source: root.sender.iconPath || root.notification.icon || ""
            insetArtwork: root.sender.supportsFullBleedIcon !== true
            fallbackColor: Theme.palette.surfaceRaised
            tileSize: Theme.size.controlSmall
            interactive: false
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.small
                LogosText {
                    Layout.fillWidth: true
                    text: root.sender.displayName || root.notification.app || ""
                    textFormat: Text.PlainText
                    color: Theme.palette.textSecondary
                    font.pixelSize: Theme.typography.secondaryText
                    elide: Text.ElideRight
                }
                LogosText {
                    visible: root.timeText !== ""
                    text: root.timeText
                    color: Theme.palette.textTertiary
                    font.pixelSize: Theme.typography.secondaryText
                }
            }
            LogosText {
                Layout.fillWidth: true
                text: root.notification.title || ""
                textFormat: Text.PlainText
                color: root.notification.level === "error" ? Theme.palette.error : Theme.palette.text
                font.pixelSize: Theme.typography.primaryText
                font.weight: root.notification.read ? Theme.typography.weightRegular : Theme.typography.weightMedium
                wrapMode: Text.Wrap
            }
            LogosText {
                Layout.fillWidth: true
                visible: (root.notification.body || "") !== ""
                text: root.notification.body || ""
                textFormat: Text.PlainText
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }
        }
        LogosIconButton {
            objectName: root.objectName + ".dismiss"
            Layout.alignment: Qt.AlignTop
            iconSource: LogosIcons.close
            flat: true
            Accessible.name: qsTr("Dismiss")
            onClicked: root.dismissed()
        }
    }
}
