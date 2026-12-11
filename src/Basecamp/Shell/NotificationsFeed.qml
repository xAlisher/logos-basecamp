pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons

// What apps posted (basecamp.notifications.post), newest first. The bell's
// list; Basecamp's own events are Activity (ActivityFeed), not here.
// Data in, signals out: the host owns the notifications (NotificationCenter).
//   items     NotificationCenter.items: [{ id, app, title, body, level, icon, time, read }]
//   apps      backend.launcherApps, for each sender's name and icon
//   closable  a close button beside Clear all (the panel)
ColumnLayout {
    id: root

    property var items: []
    property var apps: []
    property bool closable: false

    // A notification was clicked: open its sender (which dismisses it).
    signal activated(string id)
    signal dismissed(string id)
    signal clearRequested()
    signal closeRequested()

    spacing: Theme.spacing.small

    function appOf(name) {
        for (const a of root.apps) if (a.name === name) return a
        return {}
    }
    function ago(ms) {
        const s = Math.max(0, Math.floor((Date.now() - ms) / 1000))
        if (s < 60) return qsTr("just now")
        if (s < 3600) return qsTr("%1 min ago").arg(Math.floor(s / 60))
        if (s < 86400) return qsTr("%1 h ago").arg(Math.floor(s / 3600))
        return new Date(ms).toLocaleDateString(Qt.locale(), Locale.ShortFormat)
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacing.small
        LogosText {
            Layout.fillWidth: true
            text: qsTr("Notifications")
            font.pixelSize: Theme.typography.subtitleText
            font.weight: Theme.typography.weightMedium
        }
        LogosLink {
            objectName: root.objectName + ".clear"
            visible: root.items.length > 0
            text: qsTr("Clear all")
            underline: false
            onActivated: root.clearRequested()
        }
        LogosIconButton {
            objectName: root.objectName + ".close"
            visible: root.closable
            iconSource: LogosIcons.close
            flat: true
            Accessible.name: qsTr("Close notifications")
            onClicked: root.closeRequested()
        }
    }

    LogosText {
        objectName: root.objectName + ".empty"
        visible: root.items.length === 0
        Layout.fillWidth: true
        text: qsTr("No notifications. Apps you allow in Settings › Notifications tell you here when something happens.")
        color: Theme.palette.textTertiary
        font.pixelSize: Theme.typography.secondaryText
        wrapMode: Text.Wrap
    }

    ListView {
        id: list
        objectName: root.objectName + ".list"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: Theme.spacing.tiny
        model: root.items
        boundsBehavior: Flickable.StopAtBounds

        delegate: NotificationCard {
            required property var modelData
            required property int index
            objectName: root.objectName + ".item." + index
            width: ListView.view.width
            notification: modelData
            sender: root.appOf(modelData.app)
            timeText: root.ago(modelData.time)
            onActivated: root.activated(modelData.id)
            onDismissed: root.dismissed(modelData.id)
        }
    }
}
