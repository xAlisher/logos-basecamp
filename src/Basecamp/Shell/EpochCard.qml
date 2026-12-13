import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Basecamp.Installer

// Home's Epoch widget: the chain's clock as the Blockchain node reports it
// (NodeStatus.chain.time; NodeStates::timeFrom). The epoch, how far through
// it the chain is and when the next starts, and the slot. Between the
// node's answers the slot advances by the node's own slot length, so the
// clock moves every second; each answer sets it again.
//
//   time      { known, epoch, slot, slotMs, slotsPerEpoch, epochStartSlot }
//   ticking   the card is on screen (the second timer runs only then)
ColumnLayout {
    id: root

    property var time: ({})
    property bool ticking: false

    readonly property bool known: root.time.known === true
    readonly property bool hasLength: root.known && root.time.slotsPerEpoch > 0 && root.time.epochStartSlot >= 0
    // When `time` arrived, and the slot since then.
    property double answeredAt: Date.now()
    property double now: Date.now()
    onTimeChanged: { root.answeredAt = Date.now(); root.now = root.answeredAt }
    readonly property double slot: !root.known ? 0
        : root.time.slot + (root.time.slotMs > 0 ? Math.floor((root.now - root.answeredAt) / root.time.slotMs) : 0)
    readonly property double intoEpoch: root.hasLength ? Math.max(0, root.slot - root.time.epochStartSlot) : 0
    readonly property double progress: root.hasLength ? Math.min(1, root.intoEpoch / root.time.slotsPerEpoch) : 0
    readonly property double slotsLeft: root.hasLength ? Math.max(0, root.time.slotsPerEpoch - root.intoEpoch) : 0

    spacing: Theme.spacing.small

    Timer {
        interval: 1000
        repeat: true
        running: root.ticking && root.known
        onTriggered: root.now = Date.now()
    }

    function number(n) { return Number(n).toLocaleString(Qt.locale(), "f", 0) }
    function duration(ms) {
        const min = Math.max(0, Math.round(ms / 60000))
        if (min < 60) return qsTr("%1 min").arg(min)
        const h = Math.floor(min / 60)
        if (h < 48) return Stages.fill(qsTr("%1 h %2 min"), h, min % 60)
        return Stages.fill(qsTr("%1 d %2 h"), Math.floor(h / 24), h % 24)
    }

    LogosText {
        objectName: "newTab.epoch.title"
        Layout.fillWidth: true
        text: qsTr("Epoch")
        font.pixelSize: Theme.typography.secondaryText
        font.weight: Theme.typography.weightMedium
        color: Theme.palette.textSecondary
    }
    LogosText {
        objectName: "newTab.epoch.none"
        visible: !root.known
        Layout.fillWidth: true
        text: qsTr("The chain's clock shows here while your Blockchain node runs.")
        color: Theme.palette.textSecondary
        font.pixelSize: Theme.typography.secondaryText
        wrapMode: Text.Wrap
    }

    RowLayout {
        visible: root.known
        Layout.fillWidth: true
        spacing: Theme.spacing.small
        LogosText {
            objectName: "newTab.epoch.number"
            text: qsTr("Epoch %1").arg(root.known ? root.number(root.time.epoch) : "")
            font.pixelSize: Theme.typography.titleText
            font.weight: Theme.typography.weightMedium
        }
        Item { Layout.fillWidth: true }
        LogosText {
            objectName: "newTab.epoch.percent"
            visible: root.hasLength
            text: qsTr("%1%").arg(Math.floor(root.progress * 100))
            color: Theme.palette.textSecondary
            font.pixelSize: Theme.typography.primaryText
        }
    }
    LogosProgressBar {
        objectName: "newTab.epoch.bar"
        visible: root.hasLength
        Layout.fillWidth: true
        from: 0
        to: 1
        value: root.progress
    }
    LogosText {
        objectName: "newTab.epoch.next"
        visible: root.hasLength
        Layout.fillWidth: true
        text: qsTr("Next epoch in %1").arg(root.duration(root.slotsLeft * root.time.slotMs))
        font.pixelSize: Theme.typography.primaryText
    }
    LogosText {
        objectName: "newTab.epoch.slot"
        visible: root.known
        Layout.fillWidth: true
        text: root.time.slotMs > 0
              ? Stages.fill(qsTr("Slot %1 · one every %2 s"), root.number(root.slot), root.time.slotMs / 1000)
              : qsTr("Slot %1").arg(root.number(root.slot))
        color: Theme.palette.textSecondary
        font.pixelSize: Theme.typography.secondaryText
        elide: Text.ElideRight
    }

    Item { Layout.fillHeight: true }
}
