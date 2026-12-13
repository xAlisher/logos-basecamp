import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls

// Home's Logos Nodes widget: the Blockchain, Messaging and Storage nodes,
// each as its module reports it (app/NodeStatus.h; nothing guessed, G8).
// A row: its app's icon, the node's name, a badge for its state, what the
// module said beside it (block height, connection, peers) and, for
// Messaging, where its RLN stands. Its button stops a running node, else
// opens (or installs) the app that starts it: starting needs the app's own
// configuration, so the widget does not.
//
//   nodes   NodeStatus.nodes
//   apps    app name -> { title, icon, fullBleed, state, repositoryUrl }
//           (homeSearch.app), for the icon and Open / Install
ColumnLayout {
    id: root

    property var nodes: []
    property var apps: ({})

    signal stopRequested(string id)
    signal openRequested(string app)
    signal installRequested(string app, string repositoryUrl)

    spacing: Theme.spacing.medium

    function nodeName(id) {
        return id === "blockchain" ? qsTr("Blockchain")
             : id === "messaging" ? qsTr("Messaging")
             : id === "storage" ? qsTr("Storage") : id
    }
    function stateText(n) {
        if (n.state === "running")
            return n.id === "blockchain" ? qsTr("Online") : n.id === "messaging" ? qsTr("Connected") : qsTr("Running")
        if (n.state === "starting")
            return n.id === "blockchain" ? (n.detail.mode || qsTr("Starting")) : qsTr("Partly connected")
        if (n.state === "unknown") return qsTr("No answer")
        return qsTr("Not running")
    }
    function stateColor(state) {
        return state === "running" ? Theme.palette.success
             : state === "starting" ? Theme.palette.warning
             : state === "unknown" ? Theme.palette.error : Theme.palette.textTertiary
    }
    // What the module said beside its state; "" when it said nothing more.
    function detailText(n) {
        const d = n.detail || {}
        if (d.height !== undefined) return qsTr("Block %1").arg(Number(d.height).toLocaleString(Qt.locale(), "f", 0))
        if (d.peers !== undefined) return d.peers === 1 ? qsTr("1 peer") : qsTr("%1 peers").arg(d.peers)
        return ""
    }
    function rlnText(n) {
        const s = n.rln === "Ready" ? qsTr("ready") : n.rln === "Initializing" ? qsTr("starting")
                : n.rln === "Failed" ? qsTr("failed") : n.rln === "Disabled" ? qsTr("off") : ""
        return s ? qsTr("RLN %1").arg(s) : ""
    }
    // stop | open | install | "" (nothing the widget can do)
    function action(n) {
        if (n.canStop) return "stop"
        const a = root.apps[n.app] || {}
        return a.state === "running" || a.state === "installed" ? "open"
             : a.state === "available" ? "install" : ""
    }

    LogosText {
        objectName: "newTab.nodes.title"
        Layout.fillWidth: true
        text: qsTr("Logos Nodes")
        font.pixelSize: Theme.typography.secondaryText
        font.weight: Theme.typography.weightMedium
        color: Theme.palette.textSecondary
    }

    Repeater {
        model: root.nodes
        delegate: RowLayout {
            id: row
            required property var modelData
            readonly property var app: root.apps[modelData.app] || {}
            readonly property string act: root.action(modelData)
            objectName: "newTab.nodes." + modelData.id
            Layout.fillWidth: true
            spacing: Theme.spacing.medium

            LogosTile {
                Layout.alignment: Qt.AlignTop
                label: root.nodeName(row.modelData.id)
                source: row.app.icon || ""
                insetArtwork: row.app.fullBleed !== true
                fallbackColor: Theme.palette.surfaceRaised
                tileSize: Theme.size.controlLarge
                interactive: false
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacing.tiny
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing.small
                    LogosText {
                        Layout.fillWidth: true
                        text: root.nodeName(row.modelData.id)
                        font.pixelSize: Theme.typography.primaryText
                        font.weight: Theme.typography.weightMedium
                        elide: Text.ElideRight
                    }
                    LogosBadge {
                        objectName: "newTab.nodes." + row.modelData.id + ".state"
                        text: root.stateText(row.modelData)
                        color: root.stateColor(row.modelData.state)
                    }
                }
                LogosText {
                    objectName: "newTab.nodes." + row.modelData.id + ".detail"
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: [root.detailText(row.modelData), root.rlnText(row.modelData)].filter(t => t).join("  ·  ")
                    color: row.modelData.rln === "Failed" ? Theme.palette.error : Theme.palette.textSecondary
                    font.pixelSize: Theme.typography.secondaryText
                    elide: Text.ElideRight
                }
                // Why RLN failed, as the module put it.
                LogosText {
                    Layout.fillWidth: true
                    visible: row.modelData.rln === "Failed" && text !== ""
                    text: row.modelData.rlnMessage || ""
                    color: Theme.palette.textSecondary
                    font.pixelSize: Theme.typography.secondaryText
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
            }
            LogosButton {
                objectName: "newTab.nodes." + row.modelData.id + ".action"
                Layout.alignment: Qt.AlignTop
                visible: row.act !== ""
                enabled: !row.modelData.busy
                text: row.act === "stop" ? (row.modelData.busy ? qsTr("Stopping") : qsTr("Stop"))
                    : row.act === "install" ? qsTr("Install") : qsTr("Open")
                onClicked: {
                    if (row.act === "stop") root.stopRequested(row.modelData.id)
                    else if (row.act === "install") root.installRequested(row.modelData.app, row.app.repositoryUrl || "")
                    else root.openRequested(row.modelData.app)
                }
            }
        }
    }

    Item { Layout.fillHeight: true }
}
