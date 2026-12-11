pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons

import "Feed.js" as Feed

// The feed (docs/experiments/OBJECTS.md "Feed"): what apps published and
// posted, newest first, a row each (FeedRow), and in the Activity panel
// Basecamp's own events among them, marked as Basecamp's. Data in, signals
// out: the host owns the rows (backend.homeFeed), the shell its Activity.
//   rows        feed rows, newest first (app/HomeFeed.h; Feed.hostRows)
//   total       how many the host had before its cap (200)
//   apps        backend.launcherApps: each row's app name and icon
//   newIds      row id -> true: new on this visit (a dot)
//   filterable  a search field and pills (the Activity panel, #44)
//   scrolls     true: the list scrolls in the height it is given
//   closable    a close button (the panel)
//   clearText   a link that asks to clear (Basecamp's events); "" for none
ColumnLayout {
    id: root

    property var rows: []
    property int total: rows.length
    property var apps: []
    property var newIds: ({})
    property string title: qsTr("Feed")
    property string emptyText: qsTr("Nothing yet. What your apps publish, a payment or a message, shows up here, newest first.")
    property bool filterable: false
    property bool scrolls: true
    property bool closable: false
    property string clearText: ""
    // Rows drawn at once; Show more adds a page.
    property int pageSize: 30
    property int shown: pageSize

    signal activated(var row)
    signal dismissed(var row)
    signal clearRequested()
    signal closeRequested()

    // The filters (filterable): a pill ("" all, "basecamp", a type) and text.
    property string pill: ""
    property string query: ""
    readonly property var pills: Feed.pills(root.rows)
    readonly property var shownRows: root.filterable
        ? Feed.filter(root.rows, root.pill, root.query, r => r.source === "basecamp" ? qsTr("Basecamp") : root.sourceOf(r.app).label) : root.rows
    onPillsChanged: if (root.pill !== "" && !root.pills.some(p => p.id === root.pill)) root.pill = ""
    onPillChanged: root.shown = root.pageSize
    onQueryChanged: root.shown = root.pageSize

    spacing: Theme.spacing.small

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
    function pillText(id) {
        if (id === "basecamp") return qsTr("Basecamp")
        const names = { account: qsTr("Accounts"), asset: qsTr("Assets"), transaction: qsTr("Transactions"),
                        message: qsTr("Messages"), post: qsTr("Posts"), community: qsTr("Communities"),
                        contact: qsTr("Contacts"), news: qsTr("News"), notification: qsTr("Notifications") }
        return names[id] || root.typeText(id)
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

    LogosSearchBar {
        objectName: root.objectName + ".search"
        visible: root.filterable && root.rows.length > 0
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(Theme.size.touchTarget, Theme.size.controlLarge)
        placeholderText: qsTr("Search activity…")
        onTextChanged: root.query = text
    }

    // A pill for all, Basecamp's events, and each type apps used, with how many.
    Flow {
        objectName: root.objectName + ".pills"
        visible: root.filterable && root.pills.length > 1
        Layout.fillWidth: true
        spacing: Theme.spacing.small
        Repeater {
            model: root.filterable ? [{ id: "", count: root.rows.length }].concat(root.pills) : []
            delegate: FilterPill {
                required property var modelData
                objectName: root.objectName + ".pill." + (modelData.id || "all")
                text: (modelData.id ? root.pillText(modelData.id) : qsTr("All")) + "  " + modelData.count
                checked: root.pill === modelData.id
                onClicked: root.pill = modelData.id
            }
        }
    }

    LogosText {
        objectName: root.objectName + ".empty"
        visible: root.shownRows.length === 0
        Layout.fillWidth: true
        text: root.rows.length === 0 ? root.emptyText : qsTr("Nothing matches.")
        color: Theme.palette.textTertiary
        font.pixelSize: Theme.typography.secondaryText
        wrapMode: Text.Wrap
    }

    ListView {
        id: list
        objectName: root.objectName + ".list"
        Layout.fillWidth: true
        Layout.fillHeight: root.scrolls
        Layout.preferredHeight: root.scrolls ? -1 : contentHeight
        interactive: root.scrolls
        clip: true
        spacing: Theme.spacing.tiny
        model: root.shownRows.slice(0, root.shown)
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true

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
