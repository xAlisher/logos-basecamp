pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import Logos.Controls
import Logos.Theme

// Settings → Notifications: which apps may tell you something happened
// (docs/experiments/NOTIFICATIONS.md), and whether Basecamp hands them to the
// desktop while it is in the background. An app is listed when its manifest
// declares basecamp.notifications.post, with what it may do: All (important
// ones pinned, toasts, the dot; and activity), Activity only (its important
// ones arrive as activity), Off (what it posted goes, what comes next is
// dropped). The app is never told.
// Data in, signals out.
Item {
    id: root

    // [{ name, displayName, icon, mode: "all" | "activity" | "off" }]
    property var apps: []
    property bool desktop: true

    signal appModeRequested(string app, string mode)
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
                    text: qsTr("What apps tell you. Important: a toast and a dot, kept on top of Activity until you have seen it, or done it when it asks something of you. Activity: a line in the feed. Each app may send both, only activity, or nothing.")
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
                        accessory: LogosComboBox {
                            objectName: "notifications.mode." + appRow.modelData.name
                            implicitWidth: Math.min(150, appRow.width / 2)
                            textRole: "text"
                            valueRole: "key"
                            model: [
                                { key: "all", text: qsTr("All") },
                                { key: "activity", text: qsTr("Activity only") },
                                { key: "off", text: qsTr("Off") }
                            ]
                            currentIndex: Math.max(0, ["all", "activity", "off"].indexOf(appRow.modelData.mode))
                            Accessible.name: qsTr("Notifications from %1").arg(appRow.title)
                            onActivated: index => root.appModeRequested(appRow.modelData.name, model[index].key)
                        }
                    }
                }
            }
        }
    }
}
