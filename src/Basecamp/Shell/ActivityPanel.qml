import QtQuick
import QtQuick.Layouts

import Logos.Theme

// The Activity panel the tab bar's Activity button opens, on the window's
// right edge under the tab bar (desktop and tablet; at phone width Activity
// is on home). Context: `activityLog` (ActivityLog), `backend` (app icons).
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

    ActivityFeed {
        objectName: "activityPanel.feed"
        anchors.fill: parent
        anchors.margins: Theme.spacing.large
        entries: activityLog.entries
        apps: backend.launcherApps || []
        scrolls: true
        closable: true
        onClearRequested: activityLog.clear()
        onCloseRequested: root.closeRequested()
    }
}
