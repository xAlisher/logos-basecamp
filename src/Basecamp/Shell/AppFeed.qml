pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons
import Basecamp.Icons

import "Feed.js" as Feed

// Activity (docs/experiments/NOTIFICATIONS.md, OBJECTS.md "Feed"), in two
// tiers. On top, Important: the pinned notifications apps posted, each with
// ✕ (done: it moves down into the feed) and Clear. Under it the feed:
// what apps published, the notifications already read and, where the view
// passes them, Basecamp's own events, newest first, a row each (FeedRow).
// Data in, signals out: the host owns the rows (backend.homeFeed,
// NotificationCenter), the shell its ActivityLog.
//   important   pinned notifications as rows (Feed.pinned): important ones not
//               seen yet, or with an action not done; on top, tinted
//   rows        feed rows, newest first (app/HomeFeed.h; Feed.hostRows)
//   total       how many the host had before its cap (200)
//   apps        backend.launcherApps: each row's app name and icon
//   newIds      row id -> true: new on this visit (a dot)
//   filterable  one row of filter pills over the feed, the rest under More (the panel, #44)
//   closable    a close button (the panel)
//   settingsable a settings button just before it (the panel as the phone page)
ColumnLayout {
    id: root

    property var important: []
    property var rows: []
    property int total: rows.length
    property var apps: []
    property var newIds: ({})
    property string title: qsTr("Activity")
    property string emptyText: qsTr("Nothing yet. What your apps tell you shows up here, newest first; what is important stays on top until you have seen it.")
    property bool filterable: false
    property bool closable: false
    // Earlier's Clear (empties the whole feed): off where the card shows part
    // of it (an Activity widget for one tag), so it never clears rows unseen.
    property bool clearable: true
    // A settings button just before the close button (the panel as the
    // phone page): the notification settings (settingsRequested).
    property bool settingsable: false
    // A bell before the close button (the panel): toasts on or off.
    property bool muteable: false
    property bool muted: false
    // A card of one tier only (an Activity widget for one tag): no tier
    // lines (Important · n, Earlier); its Clear sits on the title line.
    property bool singleTier: false
    // Rows drawn at once; Show more adds a page.
    property int pageSize: 30
    property int shown: pageSize

    signal activated(var row)
    // ✕ on a read notification in the feed: remove it.
    signal dismissed(var row)
    // ✕ on a pinned one: done, it moves down into the feed.
    signal done(var row)
    signal allDone()
    signal clearRequested()
    signal closeRequested()
    signal settingsRequested()
    signal muteToggled()

    // The filter (filterable): a pill, "" all, "basecamp" or a type.
    property string pill: ""
    readonly property var pills: Feed.pills(root.rows)
    readonly property var shownRows: root.filterable ? Feed.filter(root.rows, root.pill, "") : root.rows
    // All, then the pills, each { id, count }.
    readonly property var allPills: root.filterable ? [{ id: "", count: root.rows.length }].concat(root.pills) : []
    // What the feed sits on: the pill row fades into it at an edge with more.
    property color backdrop: Theme.palette.background
    onPillsChanged: if (root.pill !== "" && !root.pills.some(p => p.id === root.pill)) root.pill = ""
    onPillChanged: root.shown = root.pageSize

    spacing: Theme.spacing.small

    // Anything at all in either tier.
    readonly property bool anything: root.important.length > 0 || root.rows.length > 0

    component TierLabel: LogosText {
        font.pixelSize: Theme.typography.secondaryText
        font.weight: Theme.typography.weightMedium
        color: Theme.palette.textSecondary
        elide: Text.ElideRight
    }

    function sourceOf(app) { return Feed.sourceOf(app, root.apps) }
    function typeText(type) {
        const names = { account: qsTr("Account"), asset: qsTr("Asset"), transaction: qsTr("Transaction"),
                        message: qsTr("Message"), post: qsTr("Post"), community: qsTr("Community"),
                        contact: qsTr("Contact"), news: qsTr("News"), notification: qsTr("Notification") }
        if (names[type]) return names[type]
        if (type === "basecamp" || !type) return ""
        // An app's own type, x.<app>.<name>: its name.
        const parts = String(type).split(".")
        return parts[parts.length - 1]
    }
    function pillLabel(p) {
        return (p.id ? root.pillText(p.id) : qsTr("All")) + "  " + p.count
    }

    function pillText(id) { return Feed.tagText(id) }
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
            objectName: root.objectName + ".title"
            Layout.fillWidth: true
            text: root.title
            font.pixelSize: root.closable ? Theme.typography.subtitleText : Theme.typography.secondaryText
            font.weight: Theme.typography.weightMedium
            color: root.closable ? Theme.palette.text : Theme.palette.textSecondary
            elide: Text.ElideRight
        }
        // One tier: its Clear here. What is important is marked done; the
        // feed is emptied (clearable).
        LogosLink {
            objectName: root.objectName + ".titleClear"
            visible: root.singleTier && (root.important.length > 0 || (root.clearable && root.rows.length > 0))
            text: qsTr("Clear")
            underline: false
            onActivated: root.important.length > 0 ? root.allDone() : root.clearRequested()
        }
        LogosIconButton {
            objectName: root.objectName + ".mute"
            visible: root.muteable
            iconSource: root.muted ? BasecampIcons.bellOff : BasecampIcons.bell
            iconColor: isActive ? Theme.palette.text : Theme.palette.textTertiary
            flat: true
            Accessible.name: root.muted ? qsTr("Turn toasts on") : qsTr("Mute toasts")
            onClicked: root.muteToggled()
            LogosToolTip {
                text: root.muted ? qsTr("Toasts are off. Turn them on") : qsTr("Mute toasts")
                placement: LogosToolTip.Bottom
                visible: parent.hovered
            }
        }
        LogosIconButton {
            objectName: root.objectName + ".settings"
            visible: root.closable && root.settingsable
            iconSource: BasecampIcons.settings
            iconColor: isActive ? Theme.palette.text : Theme.palette.textTertiary
            flat: true
            Accessible.name: qsTr("Notification settings")
            onClicked: root.settingsRequested()
        }
        LogosIconButton {
            objectName: root.objectName + ".close"
            visible: root.closable
            iconSource: LogosIcons.close
            // Brightens on hover, as the tabs' ✕ does.
            iconColor: isActive ? Theme.palette.text : Theme.palette.textTertiary
            flat: true
            Accessible.name: qsTr("Close %1").arg(root.title)
            onClicked: root.closeRequested()
        }
    }

    ListView {
        id: list
        objectName: root.objectName + ".list"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: Theme.spacing.tiny
        model: root.shownRows.slice(0, root.shown)
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        // At the top until the person scrolls away from it (the header's pin).
        property bool pinnedTop: true
        onMovementEnded: pinnedTop = atYBeginning
        // No current row, ever: the list is a focus scope that gives its
        // current row the focus (a ring on a row nobody tabbed to), and it
        // makes row 0 current again whenever its rows change. Rows are Tab stops.
        currentIndex: -1
        onCurrentIndexChanged: {
            if (currentIndex === -1) return
            const row = currentItem
            currentIndex = -1
            if (row) row.focus = false
        }

        // The tier on top, then the feed's search, pills and empty line.
        header: Column {
            width: ListView.view ? ListView.view.width : 0
            spacing: Theme.spacing.small
            bottomPadding: Theme.spacing.small
            // The list keeps contentY when its header grows or shrinks, which
            // would hide what is pinned above the top: unless the person
            // scrolled away from the top, the view stays at the top.
            onHeightChanged: if (list.pinnedTop) Qt.callLater(list.positionViewAtBeginning)

            Column {
                objectName: root.objectName + ".important"
                width: parent.width
                spacing: Theme.spacing.tiny
                visible: root.important.length > 0
                RowLayout {
                    visible: !root.singleTier
                    width: parent.width
                    spacing: Theme.spacing.small
                    TierLabel {
                        objectName: root.objectName + ".important.label"
                        Layout.fillWidth: true
                        text: qsTr("Important · %1").arg(root.important.length)
                    }
                    LogosLink {
                        objectName: root.objectName + ".important.all"
                        visible: root.important.length > 1
                        text: qsTr("Clear")
                        underline: false
                        onActivated: root.allDone()
                    }
                }
                Repeater {
                    model: root.important
                    delegate: FeedRow {
                        required property var modelData
                        required property int index
                        objectName: root.objectName + ".important." + index
                        width: parent ? parent.width : 0
                        row: modelData
                        source: root.sourceOf(modelData.app)
                        isNew: modelData.unseen === true
                        actionText: modelData.action || ""
                        timeText: root.ago(modelData.time)
                        dismissText: qsTr("Dismiss")
                        onActivated: root.activated(modelData)
                        onActionTriggered: root.activated(modelData)
                        onDismissed: root.done(modelData)
                    }
                }
            }

            // Earlier, and Clear: the feed empties (Basecamp's events go, the
            // rest is left out from now on; new rows show).
            RowLayout {
                visible: root.rows.length > 0 && !root.singleTier
                width: parent.width
                spacing: Theme.spacing.small
                TierLabel {
                    objectName: root.objectName + ".feedLabel"
                    Layout.fillWidth: true
                    topPadding: root.important.length > 0 ? Theme.spacing.small : 0
                    // Everything not in Important (no time claim: an old
                    // row can be here while a new one is still important).
                    text: qsTr("Everything else")
                }
                LogosLink {
                    objectName: root.objectName + ".clear"
                    visible: root.clearable
                    Layout.alignment: Qt.AlignBottom
                    text: qsTr("Clear")
                    underline: false
                    onActivated: root.clearRequested()
                }
            }

            // One row of every pill, dragged (or wheeled) sideways; an edge
            // with more beyond it fades into the backdrop. The picked pill
            // scrolls into view.
            ListView {
                id: pillRow
                objectName: root.objectName + ".pills"
                visible: root.filterable && root.pills.length > 1
                width: parent.width
                height: visible ? contentItem.childrenRect.height : 0
                orientation: ListView.Horizontal
                spacing: Theme.spacing.small
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.allPills
                delegate: FilterPill {
                    required property var modelData
                    required property int index
                    objectName: root.objectName + ".pill." + (modelData.id || "all")
                    text: root.pillLabel(modelData)
                    checked: root.pill === modelData.id
                    onClicked: {
                        root.pill = modelData.id
                        pillRow.positionViewAtIndex(index, ListView.Contain)
                    }
                }

                component Fade: Rectangle {
                    required property bool leftEdge
                    width: Theme.spacing.xxlarge
                    height: pillRow.height
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: leftEdge ? root.backdrop : "transparent" }
                        GradientStop { position: 1; color: leftEdge ? "transparent" : root.backdrop }
                    }
                }
                Fade {
                    objectName: root.objectName + ".pills.fadeRight"
                    leftEdge: false
                    parent: pillRow
                    anchors.right: parent.right
                    visible: !pillRow.atXEnd
                }
                Fade {
                    objectName: root.objectName + ".pills.fadeLeft"
                    leftEdge: true
                    parent: pillRow
                    anchors.left: parent.left
                    visible: !pillRow.atXBeginning
                }
            }

            LogosText {
                objectName: root.objectName + ".empty"
                visible: root.shownRows.length === 0
                width: parent.width
                text: !root.anything ? root.emptyText
                    : root.rows.length === 0 ? qsTr("Nothing else yet. What your apps publish, and what you have read, shows up here.")
                    : qsTr("Nothing matches.")
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.Wrap
            }
        }

        delegate: FeedRow {
            required property var modelData
            required property int index
            objectName: root.objectName + ".row." + index
            width: ListView.view.width
            row: modelData
            source: modelData.source === "basecamp" ? ({}) : root.sourceOf(modelData.app)
            isNew: root.newIds[modelData.id] === true
            timeText: root.ago(modelData.time)
            dismissText: qsTr("Remove")
            onActivated: root.activated(modelData)
            onDismissed: root.dismissed(modelData)
        }

        footer: Column {
            width: ListView.view ? ListView.view.width : 0
            topPadding: visible ? Theme.spacing.small : 0
            spacing: Theme.spacing.small
            visible: more.visible || capped.visible
            LogosButton {
                id: more
                objectName: root.objectName + ".more"
                visible: root.shownRows.length > root.shown
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Show more (%1)").arg(root.shownRows.length - root.shown)
                onClicked: root.shown += root.pageSize
            }
            LogosText {
                id: capped
                objectName: root.objectName + ".capped"
                visible: !more.visible && root.total > root.rows.length
                width: parent.width
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                text: Feed.fill(qsTr("Showing the newest %1 of %2. Search on home finds the rest."),
                                [root.rows.length, root.total])
                color: Theme.palette.textTertiary
                font.pixelSize: Theme.typography.secondaryText
            }
        }
    }
}
