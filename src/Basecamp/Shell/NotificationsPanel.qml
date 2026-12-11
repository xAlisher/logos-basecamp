import QtQuick

import Logos.Theme

// The bell's panel: what apps posted, on the window's right edge under the
// tab bar (desktop and tablet), or the whole page above the one bar (phone).
// Context: `notifications` (NotificationCenter), `backend` (app names, icons).
Rectangle {
    id: root

    signal closeRequested()

    color: Theme.palette.background

    // The edge against the page it covers.
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Theme.size.borderWidth
        color: Theme.palette.border
    }

    NotificationsFeed {
        objectName: "notificationsPanel.feed"
        anchors.fill: parent
        anchors.margins: Theme.spacing.large
        items: notifications.items
        apps: backend.launcherApps || []
        closable: true
        onClearRequested: notifications.clearAll()
        onCloseRequested: root.closeRequested()
        onDismissed: id => notifications.dismiss(id)
        // Close first: opening the sender also takes the notification away.
        onActivated: id => { root.closeRequested(); notifications.activate(id) }
    }
}
