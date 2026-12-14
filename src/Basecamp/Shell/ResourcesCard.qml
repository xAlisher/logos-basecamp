import QtQuick
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Basecamp.Installer

// Home's Resources widget: what the modules running on this machine use,
// from the CPU and memory Basecamp samples every 2 s (NodeStatus.resources).
// The total, then the heaviest modules, as many as fit; its implicit height
// is the least it needs (the total and one module).
//
//   rows     [{ name, cpu, memoryMb }], heaviest first
//   nameOf   module name -> the name people know it by
ColumnLayout {
    id: root

    property var rows: []
    property var nameOf: name => name

    readonly property double totalMb: root.rows.reduce((s, r) => s + r.memoryMb, 0)
    readonly property double totalCpu: root.rows.reduce((s, r) => s + r.cpu, 0)
    readonly property double maxMb: root.rows.length > 0 ? Math.max(1, root.rows[0].memoryMb) : 1
    readonly property int rowHeight: Theme.typography.secondaryText * 2 + Theme.spacing.small * 2
    // As many as fit under the total.
    readonly property int fits: Math.max(1, Math.floor(modules.height / root.rowHeight))

    spacing: Theme.spacing.small

    function memory(mb) {
        return mb >= 1024 ? qsTr("%1 GB").arg((mb / 1024).toLocaleString(Qt.locale(), "f", 1))
                          : qsTr("%1 MB").arg(Math.round(mb))
    }

    ColumnLayout {
        id: header
        Layout.fillWidth: true
        spacing: Theme.spacing.tiny
        LogosText {
            objectName: "newTab.resources.title"
            Layout.fillWidth: true
            text: qsTr("Resources")
            font.pixelSize: Theme.typography.secondaryText
            font.weight: Theme.typography.weightMedium
            color: Theme.palette.textSecondary
        }
        LogosText {
            objectName: "newTab.resources.total"
            Layout.fillWidth: true
            text: root.rows.length === 0 ? qsTr("No modules running.")
                : Stages.fill(qsTr("%1 · %2% CPU · %3 modules"), root.memory(root.totalMb),
                              root.totalCpu.toLocaleString(Qt.locale(), "f", 1), root.rows.length)
            font.pixelSize: Theme.typography.primaryText
            font.weight: Theme.typography.weightMedium
            elide: Text.ElideRight
        }
    }

    // The modules: one at least, so that is what the card needs under the
    // total; taller, more.
    Item {
        id: modules
        Layout.fillWidth: true
        Layout.fillHeight: true
        implicitHeight: root.rows.length > 0 ? root.rowHeight : 0

        ColumnLayout {
            width: parent.width
            spacing: root.spacing

            Repeater {
                model: root.rows.slice(0, root.fits)
                delegate: ColumnLayout {
                    id: row
                    required property var modelData
                    objectName: "newTab.resources." + modelData.name
                    Layout.fillWidth: true
                    spacing: Theme.spacing.tiny
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacing.small
                        LogosText {
                            Layout.fillWidth: true
                            text: root.nameOf(row.modelData.name)
                            font.pixelSize: Theme.typography.secondaryText
                            elide: Text.ElideRight
                        }
                        LogosText {
                            text: Stages.fill(qsTr("%1 · %2%"), root.memory(row.modelData.memoryMb),
                                              row.modelData.cpu.toLocaleString(Qt.locale(), "f", 1))
                            color: Theme.palette.textSecondary
                            font.pixelSize: Theme.typography.secondaryText
                        }
                    }
                    LogosProgressBar {
                        Layout.fillWidth: true
                        implicitHeight: Theme.spacing.tiny
                        from: 0
                        to: root.maxMb
                        value: row.modelData.memoryMb
                    }
                }
            }
        }
    }
}
