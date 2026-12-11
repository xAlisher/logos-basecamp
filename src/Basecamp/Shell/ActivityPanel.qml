import QtQuick
import QtQuick.Layouts

import Logos.Theme

import "Feed.js" as Feed

// The Activity panel the tab bar's Activity button opens, on the window's
// right edge under the tab bar (desktop and tablet; at phone width home has
// the Feed and Activity widgets). October's sidebar in feed mode
// (basecamp-experiments#44): a search, pills, and the feed, which here holds
// what apps published and posted (backend.homeFeed) and Basecamp's own events
// (activityLog), newest first. Basecamp's rows carry Basecamp's mark and name;
// an app's row its own tile and name (FeedRow), so neither passes as the other.
// Context: `backend`, `activityLog`.
Rectangle {
    id: root

    signal closeRequested()

    // The panel is on screen (MainContainer): what it shows is seen.
    property bool looking: false
    property var newIds: ({})

    readonly property var notificationCenter: backend.notifications || null
    readonly property var feed: {
        backend.objectsRevision
        root.notificationCenter ? root.notificationCenter.items : null
        return backend.homeFeed ? backend.homeFeed(200) : ({ rows: [], total: 0 })
    }
    readonly property var hostRows: Feed.hostRows(activityLog.entries)
    readonly property var rows: Feed.merge(root.feed.rows, root.hostRows)

    function noteSeen() {
        if (root.looking)
            root.newIds = Feed.visit(root.newIds, root.feed.rows, refs => backend.markObjectsSeen(refs))
    }
    onFeedChanged: Qt.callLater(root.noteSeen)
    onLookingChanged: if (looking) noteSeen(); else newIds = ({})

    color: Theme.palette.background

    // The edge against the page it covers.
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Theme.size.borderWidth
        color: Theme.palette.border
    }

    AppFeed {
        objectName: "activityPanel.feed"
        anchors.fill: parent
        anchors.margins: Theme.spacing.large
        title: qsTr("Activity")
        emptyText: qsTr("Nothing yet. What your apps publish, and Basecamp's own events (installs, updates, apps that stop), show up here.")
        rows: root.rows
        total: root.feed.total + root.hostRows.length
        apps: backend.launcherApps || []
        newIds: root.newIds
        filterable: true
        closable: true
        clearText: root.hostRows.length > 0 ? qsTr("Clear Basecamp events") : ""
        onClearRequested: activityLog.clear()
        onCloseRequested: root.closeRequested()
        onActivated: row => {
            if (row.source === "notification")
                root.notificationCenter.activate(row.ref)   // opens its app, as in the bell
            else if (row.source === "object")
                backend.onAppLauncherClicked(row.app)       // its app; the object itself needs a host hook
            root.closeRequested()
        }
        onDismissed: row => root.notificationCenter.dismiss(row.ref)
    }
}
