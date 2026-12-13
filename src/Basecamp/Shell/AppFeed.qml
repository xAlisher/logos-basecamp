pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons

import "Feed.js" as Feed

// Activity (docs/experiments/NOTIFICATIONS.md, OBJECTS.md "Feed"), in two
// tiers. On top, "needs you": the unread notifications apps posted, each with
// ✕ (read: it moves down into the feed) and Dismiss all. Under it the feed:
// what apps published, the notifications already read and, where the view
// passes them, Basecamp's own events, newest first, a row each (FeedRow).
// Data in, signals out: the host owns the rows (backend.homeFeed,
// NotificationCenter), the shell its ActivityLog.
//   needsYou    unread notifications as rows (Feed.needsYou)
//   calmText    said under "Needs you" when nothing does; "" hides the tier then
//   rows        feed rows, newest first (app/HomeFeed.h; Feed.hostRows)
//   total       how many the host had before its cap (200)
//   apps        backend.launcherApps: each row's app name and icon
//   newIds      row id -> true: new on this visit (a dot)
//   filterable  one row of filter pills over the feed, the rest under More (the panel, #44)
//   closable    a close button (the panel)
//   clearText   a link that asks to clear (Basecamp's events); "" for none
ColumnLayout {
    id: root

    property var needsYou: []
    property string calmText: ""
    property var rows: []
    property int total: rows.length
    property var apps: []
    property var newIds: ({})
    property string title: qsTr("Activity")
    property string emptyText: qsTr("Nothing yet. When an app needs you, it shows up here first. What your apps publish, a payment or a message, follows, newest first.")
    property bool filterable: false
    property bool closable: false
    property string clearText: ""
    // Rows drawn at once; Show more adds a page.
    property int pageSize: 30
    property int shown: pageSize

    signal activated(var row)
    // ✕ on a read notification in the feed: remove it.
    signal dismissed(var row)
    // ✕ on one that needs you: read, it moves down into the feed.
    signal markedRead(var row)
    signal allMarkedRead()
    signal clearRequested()
    signal closeRequested()

    // The filter (filterable): a pill, "" all, "basecamp" or a type.
    property string pill: ""
    readonly property var pills: Feed.pills(root.rows)
    readonly property var shownRows: root.filterable ? Feed.filter(root.rows, root.pill, "") : root.rows
    // All, then the pills, each { id, count }; and which of them fit one row.
    readonly property var allPills: root.filterable ? [{ id: "", count: root.rows.length }].concat(root.pills) : []
    property var pillsInRow: []
    onPillsChanged: if (root.pill !== "" && !root.pills.some(p => p.id === root.pill)) root.pill = ""
    onPillChanged: root.shown = root.pageSize

    spacing: Theme.spacing.small

    // Anything at all in either tier.
    readonly property bool anything: root.needsYou.length > 0 || root.rows.length > 0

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

    function pillText(id) {
        if (id === "basecamp") return qsTr("Basecamp")
        const names = { account: qsTr("Accounts"), asset: qsTr("Assets"), transaction: qsTr("Transactions"),
                        message: qsTr("Messages"), post: qsTr("Posts"), community: qsTr("Communities"),
                        contact: qsTr("Contacts"), news: qsTr("News"), notification: qsTr("Notifications") }
        const t = names[id] || root.typeText(id)
        return t.charAt(0).toUpperCase() + t.slice(1)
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
            objectName: root.objectName + ".title"
            Layout.fillWidth: true
            text: root.title
            font.pixelSize: root.closable ? Theme.typography.subtitleText : Theme.typography.secondaryText
            font.weight: Theme.typography.weightMedium
            color: root.closable ? Theme.palette.text : Theme.palette.textSecondary
            elide: Text.ElideRight
        }
        LogosLink {
            objectName: root.objectName + ".clear"
            visible: root.clearText !== ""
            text: root.clearText
            underline: false
            onActivated: root.clearRequested()
        }
        LogosIconButton {
            objectName: root.objectName + ".close"
            visible: root.closable
            iconSource: LogosIcons.close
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
            // would hide what needs you above the top: unless the person
            // scrolled away from the top, the view stays at the top.
            onHeightChanged: if (list.pinnedTop) Qt.callLater(list.positionViewAtBeginning)

            Column {
                objectName: root.objectName + ".needsYou"
                width: parent.width
                spacing: Theme.spacing.tiny
                visible: root.needsYou.length > 0 || (root.calmText !== "" && root.anything)
                RowLayout {
                    width: parent.width
                    spacing: Theme.spacing.small
                    TierLabel {
                        objectName: root.objectName + ".needsYou.label"
                        Layout.fillWidth: true
                        text: root.needsYou.length > 0 ? qsTr("Needs you · %1").arg(root.needsYou.length) : qsTr("Needs you")
                    }
                    LogosLink {
                        objectName: root.objectName + ".needsYou.all"
                        visible: root.needsYou.length > 1
                        text: qsTr("Dismiss all")
                        underline: false
                        onActivated: root.allMarkedRead()
                    }
                }
                LogosText {
                    objectName: root.objectName + ".needsYou.calm"
                    visible: root.needsYou.length === 0
                    width: parent.width
                    text: root.calmText
                    color: Theme.palette.textTertiary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.Wrap
                }
                Repeater {
                    model: root.needsYou
                    delegate: FeedRow {
                        required property var modelData
                        required property int index
                        objectName: root.objectName + ".needsYou." + index
                        width: parent ? parent.width : 0
                        row: modelData
                        source: root.sourceOf(modelData.app)
                        typeText: root.typeText(modelData.type)
                        isNew: true
                        timeText: root.ago(modelData.time)
                        dismissText: qsTr("Dismiss")
                        onActivated: root.activated(modelData)
                        onDismissed: root.markedRead(modelData)
                    }
                }
            }

            TierLabel {
                objectName: root.objectName + ".feedLabel"
                visible: root.needsYou.length > 0 || (root.calmText !== "" && root.anything)
                topPadding: Theme.spacing.small
                text: qsTr("Earlier")
            }

            // One row: All and the biggest pills that fit, then More with the
            // rest. A pill picked under More takes the row's last place.
            Item {
                id: pillRow
                objectName: root.objectName + ".pills"
                visible: root.filterable && root.pills.length > 1
                width: parent.width
                height: visible ? morePill.implicitHeight : 0
                onWidthChanged: Qt.callLater(pillRow.fit)
                Component.onCompleted: Qt.callLater(pillRow.fit)
                Connections {
                    target: root
                    function onAllPillsChanged() { Qt.callLater(pillRow.fit) }
                    function onPillChanged() { Qt.callLater(pillRow.fit) }
                }

                // Which pills fit one row (allPills order), keeping the picked
                // one and room for More when some don't.
            function fit() {
                const all = root.allPills
                const avail = pillRow.width, gap = Theme.spacing.small
                const w = all.map((p, i) => { const it = measureRepeater.itemAt(i); return it ? it.implicitWidth : 0 })
                const sum = w.reduce((a, b) => a + b, 0) + gap * Math.max(0, all.length - 1)
                if (avail <= 0 || sum <= avail) { root.pillsInRow = all; return }
                const sel = all.findIndex(p => p.id === root.pill)
                let used = morePill.implicitWidth + (sel >= 0 ? w[sel] + gap : 0)
                const keep = []
                for (let i = 0; i < all.length; ++i) {
                    if (i === sel) continue
                    if (used + w[i] + gap > avail) break
                    keep.push(i)
                    used += w[i] + gap
                }
                if (sel >= 0) keep.push(sel)
                keep.sort((a, b) => a - b)
                root.pillsInRow = keep.map(i => all[i])
            }

                // Measures every pill, never shown.
                Row {
                    id: measure
                    visible: false
                    Repeater {
                        id: measureRepeater
                        model: root.allPills
                        delegate: FilterPill {
                            required property var modelData
                            text: root.pillLabel(modelData)
                        }
                    }
                }

                Row {
                    spacing: Theme.spacing.small
                    Repeater {
                        model: root.pillsInRow
                        delegate: FilterPill {
                            required property var modelData
                            objectName: root.objectName + ".pill." + (modelData.id || "all")
                            text: root.pillLabel(modelData)
                            checked: root.pill === modelData.id
                            onClicked: root.pill = modelData.id
                        }
                    }
                    FilterPill {
                        id: morePill
                        objectName: root.objectName + ".pill.more"
                        visible: root.pillsInRow.length < root.allPills.length
                        text: qsTr("More") + "  ▾"
                        onClicked: moreMenu.popupUnder(morePill)
                    }
                }

                LogosMenu {
                    id: moreMenu
                    objectName: root.objectName + ".moreMenu"
                    margins: Theme.spacing.small
                    Instantiator {
                        model: root.allPills.filter(p => !root.pillsInRow.some(q => q.id === p.id))
                        delegate: LogosMenuItem {
                            required property var modelData
                            objectName: root.objectName + ".more." + (modelData.id || "all")
                            text: root.pillLabel(modelData)
                            onTriggered: root.pill = modelData.id
                        }
                        onObjectAdded: (index, object) => moreMenu.insertItem(index, object)
                        onObjectRemoved: (index, object) => moreMenu.removeItem(object)
                    }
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
            typeText: root.typeText(modelData.type)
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
