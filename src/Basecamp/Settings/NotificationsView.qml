pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import Logos.Controls
import Logos.Theme

// Settings → Notifications: which apps may tell you something happened
// (docs/experiments/NOTIFICATIONS.md), and whether Basecamp hands them to the
// desktop while it is in the background. An app is listed when its manifest
// declares basecamp.notifications.post; off removes what it posted and drops
// what it posts next, without telling the app.
// Data in, signals out.
Item {
    id: root

    // [{ name, displayName, icon, enabled }]
    property var apps: []
    property bool desktop: true

    signal appEnabledRequested(string app, bool enabled)
    signal desktopRequested(bool on)

    LogosScrollView {
        id: scroll
        anchors.fill: parent
        anchors.margins: Theme.spacing.large
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth
            spacing: Theme.spacing.large

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.tiny
                LogosText {
                    Layout.fillWidth: true
                    text: qsTr("Notifications")
                    font.pixelSize: Theme.typography.panelTitleText
                    font.weight: Theme.typography.weightMedium
                    wrapMode: Text.Wrap
                }
                LogosText {
                    Layout.fillWidth: true
                    text: qsTr("What apps tell you: it waits at the top of Activity until you have seen it. Turning an app off removes what it posted and drops what comes next.")
                    font.pixelSize: Theme.typography.secondaryText
                    color: Theme.palette.textSecondary
                    wrapMode: Text.Wrap
                }
            }

            LogosListRow {
                objectName: "notifications.desktop"
                Layout.fillWidth: true
                title: qsTr("Show on the desktop")
                subtitle: qsTr("While Basecamp is in the background, also in your desktop's notifications.")
                subtitleWraps: true
                accessory: LogosSwitch {
                    objectName: "notifications.desktopSwitch"
                    checked: root.desktop
                    onToggled: root.desktopRequested(checked)
                }
            }

            LogosText {
                Layout.fillWidth: true
                text: qsTr("Apps")
                font.pixelSize: Theme.typography.subtitleText
                font.weight: Theme.typography.weightMedium
            }

            LogosText {
                objectName: "notifications.empty"
                visible: root.apps.length === 0
                Layout.fillWidth: true
                text: qsTr("No installed app sends notifications yet.")
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.Wrap
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Repeater {
                    model: root.apps
                    delegate: LogosListRow {
                        id: appRow
                        required property var modelData
                        required property int index
                        objectName: "notifications.app." + modelData.name
                        Layout.fillWidth: true
                        title: modelData.displayName || modelData.name
                        iconSource: modelData.icon || ""
                        showSeparator: index < root.apps.length - 1
                        accessory: LogosSwitch {
                            objectName: "notifications.switch." + appRow.modelData.name
                            checked: appRow.modelData.enabled
                            Accessible.name: qsTr("Notifications from %1").arg(appRow.title)
                            onToggled: root.appEnabledRequested(appRow.modelData.name, checked)
                        }
                    }
                }
            }
        }
    }
}
