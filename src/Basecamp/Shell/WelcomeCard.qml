import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls
import Logos.Icons
import Basecamp.Installer
import Basecamp.Icons

// Home's Welcome card: what Basecamp is and three first steps, in the words
// of https://logos.co/basecamp (no live numbers: they go stale). Each step's
// button says what it will really do (G8): Open an app that is installed,
// Install one the catalog has, nothing while the catalog is still being
// asked ("checking") and "Not available" for one it does not have (G2).
// Its x hides it (home's widget grid keeps that; Edit home shows it again).
// Narrow (`stacked`), the steps stack with full-width buttons.
//
// The title carries a small grey ALPHA mark. Each step is a tile: its app's
// icon (Basecamp's own glyph for Applications), what it is for, the button.
//
// Data in: `steps` [{ id, title, text, appTitle, icon, fullBleed, glyph,
// action: "open" | "install" | "checking" | "unavailable" }], `stacked`,
// `paired`. Signals out: stepActivated(step), dismissed().
ColumnLayout {
    id: root

    property var steps: []
    property bool stacked: false
    // Tiles per row when not stacked: all side by side, or two by two when
    // the card is narrow (`paired`).
    property bool paired: false


    signal stepActivated(var step)
    signal dismissed()

    function buttonText(step) {
        if (step.action === "open") return qsTr("Open %1").arg(step.appTitle)
        if (step.action === "install")
            return Stages.fill(qsTr("%1 %2"), Stages.actionWord(Types.RowAction.Install), step.appTitle)
        if (step.action === "checking") return step.appTitle
        return Stages.fill(qsTr("%1: %2"), step.appTitle, Stages.actionWord(Types.RowAction.NotAvailable))
    }

    spacing: Theme.spacing.small

    // The title and what Basecamp is, centred; ✕ in the corner, over them.
    Item {
        Layout.fillWidth: true
        Layout.topMargin: Theme.spacing.medium
        implicitHeight: titleText.implicitHeight
        // The title, centred, with a small grey ALPHA raised after it.
        LogosText {
            id: titleText
            objectName: "newTab.welcome.title"
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(implicitWidth, parent.width - (Theme.size.touchTarget + alphaMark.implicitWidth) * 2)
            text: qsTr("Welcome to Basecamp")
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Theme.typography.titleText
            font.weight: Theme.typography.weightBold
            wrapMode: Text.Wrap
        }
        LogosText {
            id: alphaMark
            objectName: "newTab.welcome.alpha"
            anchors.left: titleText.right
            anchors.leftMargin: Theme.spacing.small
            anchors.top: titleText.top
            text: qsTr("ALPHA")
            color: Theme.palette.textTertiary
            font.pixelSize: Theme.typography.secondaryText
            font.weight: Theme.typography.weightMedium
        }
        LogosIconButton {
            objectName: "newTab.welcome.close"
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: -Theme.spacing.small
            anchors.rightMargin: -Theme.spacing.small
            width: Theme.size.touchTarget
            height: Theme.size.touchTarget
            iconSource: LogosIcons.close
            // Brightens on hover, as the tabs' ✕ does.
            iconColor: isActive ? Theme.palette.text : Theme.palette.textTertiary
            flat: true
            Accessible.name: qsTr("Hide Welcome")
            onClicked: root.dismissed()
        }
    }

    LogosText {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("Local-first launcher for peer-to-peer apps built on Logos. No cloud, no accounts: your keys, data and activity stay on your machine.")
        color: Theme.palette.textSecondary
        font.pixelSize: Theme.typography.primaryText
        wrapMode: Text.Wrap
    }

    GridLayout {
        Layout.fillWidth: true
        // The rest of the card: tiles share it.
        Layout.fillHeight: true
        Layout.topMargin: Theme.spacing.large
        columns: root.stacked ? 1 : root.paired ? 2 : Math.max(1, root.steps.length)
        columnSpacing: Theme.spacing.medium
        rowSpacing: Theme.spacing.small

        Repeater {
            model: root.steps
            // A tile: on its own background, everything centred.
            delegate: Rectangle {
                id: step
                required property var modelData
                objectName: "newTab.welcome.step." + modelData.id
                Layout.fillWidth: true
                Layout.fillHeight: true
                // Equal columns: a layout weight, not a size.
                Layout.preferredWidth: 1
                implicitHeight: tile.implicitHeight + Theme.spacing.large * 2
                radius: Theme.spacing.radiusLarge
                color: Theme.palette.backgroundTertiary

                ColumnLayout {
                    id: tile
                    anchors.centerIn: parent
                    width: parent.width - Theme.spacing.large * 2
                    spacing: Theme.spacing.tiny

                    // The app's icon, or Basecamp's glyph for its own.
                    Item {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.bottomMargin: Theme.spacing.tiny
                        implicitWidth: Theme.size.controlLarge
                        implicitHeight: Theme.size.controlLarge
                        LogosTile {
                            visible: !step.modelData.glyph
                            anchors.centerIn: parent
                            label: step.modelData.appTitle
                            source: step.modelData.icon || ""
                            insetArtwork: step.modelData.fullBleed !== true
                            fallbackColor: Theme.palette.surfaceRaised
                            tileSize: Theme.size.controlLarge
                            interactive: false
                        }
                        Rectangle {
                            visible: step.modelData.glyph === true
                            anchors.fill: parent
                            radius: Theme.spacing.radiusMedium
                            color: Theme.palette.surfaceRaised
                            LogosIcon {
                                anchors.centerIn: parent
                                width: Theme.size.controlLarge * 0.6
                                height: Theme.size.controlLarge * 0.6
                                source: step.modelData.icon || ""
                                color: Theme.palette.text
                            }
                        }
                    }
                    LogosText {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: step.modelData.title
                        font.pixelSize: Theme.typography.primaryText
                        font.weight: Theme.typography.weightMedium
                        elide: Text.ElideRight
                    }
                    LogosText {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: step.modelData.text
                        color: Theme.palette.textSecondary
                        font.pixelSize: Theme.typography.secondaryText
                        // Always two lines tall, so every tile's parts sit
                        // at the same heights side by side.
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        verticalAlignment: Text.AlignTop
                        // (Stacked, nothing sits beside it: its own height.)
                        Layout.preferredHeight: root.stacked ? -1 : twoLines.implicitHeight
                    }
                    // Measures two lines of a description; not laid out.
                    LogosText {
                        id: twoLines
                        visible: false
                        text: "x\nx"
                        font.pixelSize: Theme.typography.secondaryText
                    }
                    LogosButton {
                        objectName: "newTab.welcome.button." + step.modelData.id
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: Theme.spacing.small
                        Layout.fillWidth: root.stacked
                        enabled: step.modelData.action === "open" || step.modelData.action === "install"
                        text: root.buttonText(step.modelData)
                        onClicked: root.stepActivated(step.modelData)
                    }
                }
            }
        }
    }

}
