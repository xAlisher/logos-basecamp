import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls

// Home's search dropdown (the omnibox, docs/experiments/OBJECTS.md "Search"):
// under the search bar, over the page, which stays as it is. The best few
// results in sections, apps first, then what apps published; the last row
// opens every result on the full page. Keys stay in the search bar: the page
// moves `current` and asks for activation; a click activates a row here.
// Taller than `maxHeight`, it scrolls.
//
// Data in: `rows` (ResultRow results with a `section`: "apps" or
// "objects"), `typed`, `current` (the highlighted row; rows.length is the
// "Show all" row), `maxHeight`. Signals out: activated(row),
// showAllRequested().
Rectangle {
    id: root

    property var rows: []
    property string typed: ""
    property int current: 0
    property real maxHeight: 480

    signal activated(var row)
    signal showAllRequested()

    // The row at `index` in view, for the keys.
    function reveal(index) {
        const item = index >= rows.length ? showAll : repeater.itemAt(index)
        if (!item) return
        const y = item.mapToItem(column, 0, 0).y
        if (y < flick.contentY) flick.contentY = y
        else if (y + item.height > flick.contentY + flick.height)
            flick.contentY = y + item.height - flick.height
    }
    onCurrentChanged: reveal(current)

    implicitHeight: Math.min(column.implicitHeight + Theme.spacing.small * 2, maxHeight)
    radius: Theme.spacing.radiusLarge
    color: Theme.palette.backgroundSecondary
    border.width: Theme.size.borderWidth
    border.color: Theme.palette.border

    // Clicks and the wheel stay in the dropdown, not on the page under it.
    MouseArea {
        anchors.fill: parent
        onWheel: wheel => wheel.accepted = true
    }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: Theme.spacing.small
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: column
            width: flick.width

            Repeater {
                id: repeater
                model: root.rows
                delegate: Column {
                    id: item
                    required property var modelData
                    required property int index
                    readonly property bool first: index === 0
                        || root.rows[index - 1].section !== modelData.section
                    width: column.width
                    LogosText {
                        visible: item.first
                        leftPadding: Theme.spacing.small
                        topPadding: item.index > 0 ? Theme.spacing.small : 0
                        bottomPadding: Theme.spacing.tiny
                        text: item.modelData.section === "objects" ? qsTr("In your apps") : qsTr("Apps")
                        font.pixelSize: Theme.typography.secondaryText
                        font.weight: Theme.typography.weightMedium
                        color: Theme.palette.textSecondary
                    }
                    ResultRow {
                        objectName: "newTab.suggestion." + item.modelData.key
                        width: column.width
                        result: item.modelData
                        typed: root.typed
                        highlighted: root.current === item.index
                        focusPolicy: Qt.NoFocus
                        onActivated: root.activated(item.modelData)
                    }
                }
            }

            LogosText {
                objectName: "newTab.suggestions.none"
                visible: root.rows.length === 0
                width: column.width
                padding: Theme.spacing.small
                textFormat: Text.PlainText
                text: qsTr("Nothing matches “%1”.").arg(root.typed)
                color: Theme.palette.textSecondary
                font.pixelSize: Theme.typography.secondaryText
                wrapMode: Text.Wrap
            }

            // Every result: the full page, with the type pills and related apps.
            AbstractButton {
                id: showAll
                objectName: "newTab.showAll"
                visible: root.rows.length > 0
                width: column.width
                implicitHeight: Theme.size.touchTarget
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                Accessible.name: label.text
                onClicked: root.showAllRequested()

                background: Rectangle {
                    radius: Theme.spacing.radiusLarge
                    color: showAll.pressed ? Theme.palette.backgroundTertiary
                         : showAll.hovered || root.current === root.rows.length
                           ? Theme.palette.backgroundMuted : "transparent"
                    border.width: root.current === root.rows.length ? Theme.size.borderWidth : 0
                    border.color: Theme.palette.primary
                }
                contentItem: LogosText {
                    id: label
                    leftPadding: Theme.spacing.small
                    rightPadding: Theme.spacing.small
                    verticalAlignment: Text.AlignVCenter
                    textFormat: Text.PlainText
                    text: qsTr("Show all results for “%1”").arg(root.typed)
                    color: Theme.palette.primary
                    font.pixelSize: Theme.typography.primaryText
                    elide: Text.ElideRight
                }
            }
        }
    }
}
