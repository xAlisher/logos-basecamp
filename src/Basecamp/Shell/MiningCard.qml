import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Basecamp.Installer

// Home's Mining widget: the node's proof-of-work mining and its rewards, as
// blockchain_module reports them (NodeStatus.chain.mining; NodeStates::
// miningFrom). Start or stop mining, claim what is ready, claim
// automatically. A refusal shows in the module's own words (G8).
//
//   chain        NodeStatus.chain: { time, mining, busy, error }
//   nodeOnline   the Blockchain node is Online (Logos Nodes' reading)
ColumnLayout {
    id: root

    property var chain: ({})
    property bool nodeOnline: false

    signal miningRequested(bool on)
    signal autoClaimRequested(bool on)
    signal claimRequested()
    signal openRequested()

    readonly property var mining: root.chain.mining || ({})
    readonly property bool known: root.mining.known === true
    readonly property string busy: root.chain.busy || ""
    readonly property int slotMs: (root.chain.time || {}).slotMs || 0

    spacing: Theme.spacing.small

    // Slots to words ("in 3 h 12 min"), from the chain's own slot length.
    function inTime(slots) {
        if (slots < 0 || root.slotMs <= 0) return ""
        const min = Math.round(slots * root.slotMs / 60000)
        if (min < 60) return qsTr("in %1 min").arg(Math.max(1, min))
        const h = Math.floor(min / 60)
        if (h < 48) return Stages.fill(qsTr("in %1 h %2 min"), h, min % 60)
        return qsTr("in %1 days").arg(Math.round(h / 24))
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacing.small
        LogosText {
            objectName: "newTab.mining.title"
            Layout.fillWidth: true
            text: qsTr("Mining")
            font.pixelSize: Theme.typography.secondaryText
            font.weight: Theme.typography.weightMedium
            color: Theme.palette.textSecondary
        }
        LogosBadge {
            objectName: "newTab.mining.state"
            visible: root.known
            text: root.mining.mining ? qsTr("Mining") : qsTr("Not mining")
            color: root.mining.mining ? Theme.palette.success : Theme.palette.textTertiary
        }
    }

    // No node to ask: where to start one.
    LogosText {
        objectName: "newTab.mining.noNode"
        visible: !root.known
        Layout.fillWidth: true
        text: qsTr("Mining runs in your Blockchain node. Start the node to mine here.")
        color: Theme.palette.textSecondary
        font.pixelSize: Theme.typography.secondaryText
        wrapMode: Text.Wrap
    }
    LogosButton {
        visible: !root.known
        text: qsTr("Open Blockchain")
        onClicked: root.openRequested()
    }

    // What is ready, and when the soonest goes.
    LogosText {
        objectName: "newTab.mining.rewards"
        visible: root.known
        Layout.fillWidth: true
        text: !root.mining.rewardsEnabled ? qsTr("Rewards are off on this node.")
            : root.mining.claimable < 0 ? qsTr("Rewards: no answer")
            : root.mining.claimable === 0 ? qsTr("No rewards to claim yet.")
            : root.mining.claimable === 1 ? qsTr("1 reward to claim")
            : qsTr("%1 rewards to claim").arg(root.mining.claimable)
        font.pixelSize: Theme.typography.primaryText
        font.weight: Theme.typography.weightMedium
        wrapMode: Text.Wrap
    }
    LogosText {
        objectName: "newTab.mining.expiry"
        visible: root.known && root.mining.claimable > 0 && text !== ""
        Layout.fillWidth: true
        text: root.mining.expirySlots >= 0 && root.inTime(root.mining.expirySlots) !== ""
              ? qsTr("The soonest expires %1.").arg(root.inTime(root.mining.expirySlots)) : ""
        color: Theme.palette.textSecondary
        font.pixelSize: Theme.typography.secondaryText
    }
    // Mining needs the node online: said before the button is tried.
    LogosText {
        visible: root.known && !root.mining.mining && !root.nodeOnline
        Layout.fillWidth: true
        text: qsTr("The node is still syncing; mining starts once it is online.")
        color: Theme.palette.textSecondary
        font.pixelSize: Theme.typography.secondaryText
        wrapMode: Text.Wrap
    }

    RowLayout {
        visible: root.known
        Layout.fillWidth: true
        spacing: Theme.spacing.small
        LogosButton {
            objectName: "newTab.mining.toggle"
            variant: root.mining.mining ? LogosButton.Variant.Secondary : LogosButton.Variant.Primary
            enabled: root.busy === ""
            text: root.busy === "mining" ? (root.mining.mining ? qsTr("Stopping") : qsTr("Starting"))
                : root.mining.mining ? qsTr("Stop mining") : qsTr("Start mining")
            onClicked: root.miningRequested(!root.mining.mining)
        }
        LogosButton {
            objectName: "newTab.mining.claim"
            enabled: root.busy === "" && root.mining.claimable > 0
            text: root.busy === "claim" ? qsTr("Claiming") : qsTr("Claim")
            onClicked: root.claimRequested()
        }
    }
    LogosSwitch {
        objectName: "newTab.mining.autoClaim"
        visible: root.known
        enabled: root.busy === ""
        text: qsTr("Claim automatically")
        checked: root.mining.autoClaim === true
        onToggled: root.autoClaimRequested(checked)
    }
    LogosText {
        objectName: "newTab.mining.error"
        visible: text !== ""
        Layout.fillWidth: true
        text: root.chain.error || ""
        color: Theme.palette.error
        font.pixelSize: Theme.typography.secondaryText
        wrapMode: Text.Wrap
        maximumLineCount: 3
        elide: Text.ElideRight
    }

    Item { Layout.fillHeight: true }
}
