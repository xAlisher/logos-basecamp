import QtQuick
import QtQuick.Layouts

import Logos.Theme

import "Feed.js" as Feed

// The Activity panel: one place for what happened (docs/experiments/
// NOTIFICATIONS.md). The tab bar's Activity button opens it on the window's
// right edge under the tab bar; at phone width the one bar's Activity button
// opens it as the page above the bar. Two tiers (AppFeed): "needs you", the
// unread notifications apps posted (the button's badge counts them), and under
// it October's sidebar in feed mode (basecamp-experiments#44): a search, pills,
// and what apps published, the notifications already read, and Basecamp's own
// events (activityLog), newest first. Basecamp's rows carry Basecamp's mark and
// name; an app's row its own tile and name (FeedRow), so neither passes as the
// other. Looking at the panel never reads a notification: only ✕, Dismiss all,
// a click, or the app's own tab do.
// Context: `backend`, `activityLog`.
Rectangle {
    id: root

    signal closeRequested()

    // The panel is on screen (MainContainer): the objects it shows are seen.
    property bool looking: false
    property var newIds: ({})

    readonly property var notificationCenter: backend.notifications || null
    readonly property var notificationItems: root.notificationCenter ? root.notificationCenter.items : []
    readonly property var feed: {
        backend.objectsRevision
        root.notificationItems
        return backend.homeFeed ? backend.homeFeed(200) : ({ rows: [], total: 0 })
    }
    readonly property var needsYou: Feed.needsYou(root.notificationItems)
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
        calmText: qsTr("Nothing needs you right now.")
        needsYou: root.needsYou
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
            // Close first: opening the sender moves the window's focus.
            root.closeRequested()
            if (row.source === "notification")
                root.notificationCenter.activate(row.ref)   // opens its app, reads it
            else if (row.source === "object")
                backend.onAppLauncherClicked(row.app)       // its app; the object itself needs a host hook
        }
        onMarkedRead: row => root.notificationCenter.markRead(row.ref)
        onAllMarkedRead: root.notificationCenter.markAllRead()
        onDismissed: row => root.notificationCenter.dismiss(row.ref)
    }
}
